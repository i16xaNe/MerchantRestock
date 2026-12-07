param([Parameter(Mandatory)][string]$Data,
      [string]$NinjaIconCache=(Join-Path $PSScriptRoot '../.build/ninja-icons'))
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$side=64
# GDI+ supplies BGRA scanlines. The resource uses RGBA for ImGui and Direct3D.
Add-Type -TypeDefinition @'
using System;
public static class RestockRgba {
    public static void SwapRedBlue(byte[] data) {
        for(int i=0;i<data.Length;i+=4){byte red=data[i+2];data[i+2]=data[i];data[i]=red;}
    }
}
'@
$source=(Resolve-Path $Data).Path
$outDir=[IO.Directory]::CreateDirectory((Join-Path $PSScriptRoot '../Plugins/MerchantRestock/src/Art')).FullName
$base=Get-Content (Join-Path $source 'base_items.json') -Raw | ConvertFrom-Json -AsHashtable
$unique=Get-Content (Join-Path $source 'uniques.json') -Raw | ConvertFrom-Json -AsHashtable
$index=[Collections.Generic.SortedDictionary[string,int]]::new([StringComparer]::Ordinal)
$tiles=@{}
$missing=[Collections.Generic.HashSet[string]]::new()
$stream=[IO.File]::Create((Join-Path $outDir 'inventory.rgba'))
function Add-Tile($key,$item) {
    if(!$item.visual_identity.dds_file){return}
    $art=[IO.Path]::ChangeExtension($item.visual_identity.dds_file,'.png')
    Add-Image $key $art (Join-Path $source $art)
}
function Add-Image($key,$art,$file) {
    if($index.ContainsKey($key)){return}
    if(![IO.File]::Exists($file)){[void]$missing.Add($key);return}
    if(!$tiles.ContainsKey($art)){
        $src=[Drawing.Bitmap]::new($file)
        $dst=[Drawing.Bitmap]::new($side,$side)
        $g=[Drawing.Graphics]::FromImage($dst)
        try {
            $g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $g.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::Half
            $scale=$side/[Math]::Max($src.Width,$src.Height)
            $w=[Math]::Max(1,[Math]::Round($src.Width*$scale))
            $h=[Math]::Max(1,[Math]::Round($src.Height*$scale))
            $g.DrawImage($src,[Drawing.Rectangle]::new([int](($side-$w)/2),[int](($side-$h)/2),$w,$h))
            $raw=[byte[]]::new($side*$side*4)
            $locked=$dst.LockBits([Drawing.Rectangle]::new(0,0,$side,$side),[Drawing.Imaging.ImageLockMode]::ReadOnly,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
            try {[Runtime.InteropServices.Marshal]::Copy($locked.Scan0,$raw,0,$raw.Length)} finally {$dst.UnlockBits($locked)}
            [RestockRgba]::SwapRedBlue($raw)
            $tiles[$art]=[int]($stream.Position/$raw.Length)
            $stream.Write($raw,0,$raw.Length)
        } finally {$g.Dispose();$dst.Dispose();$src.Dispose()}
    }
    $index.Add($key,$tiles[$art])
}
try {
    foreach($key in ($base.Keys | Sort-Object)){$item=$base[$key];Add-Tile $key $item
        if($item.item_class -match 'Currency' -and $item.name -and $index.ContainsKey($key)){
            $alias='currency/'+$item.name.ToLowerInvariant()
            if(!$index.ContainsKey($alias)){$index.Add($alias,$index[$key])}
        }
    }
    $jewels=@($base.GetEnumerator() | Where-Object {$_.Value.item_class -eq 'Jewel'})
    $categories=@{}
    foreach($group in @{
        weapon='Bow','Crossbow','Mace','Sceptre','Spear','Staff','Talisman','Wand','Warstaff'
        armour='Body Armour','Boots','Focii','Gloves','Helmet','Quiver','Shield'
        accessory='Amulet','Belt','Ring'
        jewel='Jewel';flask='Flask';charm='Charm'
    }.GetEnumerator()){foreach($class in $group.Value){$categories[$class]=$group.Key}}
    foreach($item in ($unique.Values | Sort-Object is_alternate_art,name,id,{$_.visual_identity.id})){
        if(!$item.name){continue}
        $key='unique/'+$item.name.ToLowerInvariant()
        $visual='visual/'+$item.visual_identity.id.ToLowerInvariant()
        Add-Tile $visual $item
        if(!$index.ContainsKey($visual)){continue}
        if(!$index.ContainsKey($key)){$index.Add($key,$index[$visual])}
        $category=$categories[$item.item_class]
        if(!$category){throw "Missing category: $($item.item_class)"}
        $catalogKey='catalog/'+$category+'/'+$item.name
        if(!$index.ContainsKey($catalogKey)){$index.Add($catalogKey,$index[$key])}
        if($item.item_class -eq 'Jewel'){
            $stem=[IO.Path]::GetFileNameWithoutExtension($item.visual_identity.dds_file)
            foreach($jewel in $jewels){
                $alias=$key+'/'+$jewel.Key
                if($jewel.Value.name -and $stem.EndsWith('_'+$jewel.Value.name,[StringComparison]::OrdinalIgnoreCase) -and !$index.ContainsKey($alias)){
                    $index.Add($alias,$index[$visual])
                }
            }
        }
    }
    $extras=Get-Content (Join-Path $PSScriptRoot 'ninja-art.json') -Raw | ConvertFrom-Json -AsHashtable
    [void][IO.Directory]::CreateDirectory($NinjaIconCache)
    foreach($entry in $extras.GetEnumerator()){
        $uri=[uri]$entry.Value.url
        $file=$uri.Segments[-1]
        if($uri.Scheme -ne 'https' -or $uri.Host -ne 'web.poecdn.com' -or $file -notmatch '^[A-Za-z0-9_-]+\.png$'){throw 'Invalid CDN art path'}
        $path=Join-Path $NinjaIconCache $file
        if(!(Test-Path -LiteralPath $path)){Invoke-WebRequest -Uri $uri -OutFile $path -ErrorAction Stop}
        $key='unique/'+$entry.Key
        if($index.ContainsKey($key)){continue}
        Add-Image $key ('cdn/'+$file) $path
        $display=[cultureinfo]::GetCultureInfo('en-US').TextInfo.ToTitleCase($entry.Key)
        $index.Add(('catalog/'+$entry.Value.category+'/'+$display),$index[$key])
    }
} finally {$stream.Dispose()}
$lines=foreach($pair in $index.GetEnumerator()){"$($pair.Key)`t$($pair.Value)"}
[IO.File]::WriteAllLines((Join-Path $outDir 'inventory.tsv'),[string[]]$lines,[Text.UTF8Encoding]::new($false))
"Mapped $($index.Count) identities to $($tiles.Count) tiles. Missing export images: $($missing.Count)."

