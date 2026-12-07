param([Parameter(Mandatory)][string]$Catalog,
      [string]$CacheDirectory=(Join-Path $PSScriptRoot '../.build/unique-cards'))
$ErrorActionPreference='Stop'
$directory=Join-Path $PSScriptRoot '../Plugins/MerchantRestock/src/Art'
$items=@{}
foreach($item in (Get-Content $Catalog -Raw | ConvertFrom-Json -AsHashtable).Values){$items[$item.name[0]]=$item}
function Plain([string]$html){
    $text=$html -replace '(?i)<br\s*/?>',' ' -replace '<[^>]+>',''
    return ([Net.WebUtility]::HtmlDecode($text) -replace '\s+',' ').Trim()
}
function CardFromPage([string]$name,[int]$language){
    $locale=if($language){'ru'}else{'us'}
    $folder=if($language){$CacheDirectory}else{Join-Path $CacheDirectory $locale}
    $slug=$name.Replace(' ','_').Replace("'","")
    $path=Join-Path $folder "$slug.html"
    if(!(Test-Path -LiteralPath $path)){
        [void][IO.Directory]::CreateDirectory($folder)
        Invoke-WebRequest "https://poe2db.tw/$locale/$slug" -OutFile $path
    }
    $html=Get-Content $path -Raw
    $start=$html.IndexOf('class="itemName"')
    $card=$html.Substring($start,$html.IndexOf('itemboximage',$start)-$start)
    $fields=@{}
    foreach($match in [regex]::Matches($card,'(?s)(?:<div )?class="(itemName(?: typeLine)?|requirements|implicitMod|explicitMod|FlavourText)"[^>]*>(.*?)</div>')){
        $type=$match.Groups[1].Value
        $fields[$type]=@($fields[$type] | Where-Object {$_})+@(Plain $match.Groups[2].Value)
    }
    if(!$fields.explicitMod -or !$fields.FlavourText){throw "Incomplete PoE2DB card: $name"}
    return @{title=$fields.itemName[0];base=$fields['itemName typeLine'][0]
             stats=@($fields.requirements)+@($fields.implicitMod)+@($fields.explicitMod);lore=$fields.FlavourText[0]}
}
function ReferenceCard([string]$name,[int]$language){
    if($name -eq 'Guiding Palm'){
        $variants=@('Guiding Palm of the Eye','Guiding Palm of the Heart','Guiding Palm of the Mind')
        $cards=@($variants | ForEach-Object {ReferenceCard $_ $language})
        $common=@($cards[0].stats | Where-Object {$cards[1].stats -contains $_ -and $cards[2].stats -contains $_})
        $stats=@($common)
        for($i=0;$i -lt $variants.Count;$i++){
            $stats+=$cards[$i].title
            $stats+=@($cards[$i].stats | Where-Object {$_ -notin $common})
        }
        return @{title=$name;base=$cards[0].base;stats=$stats;lore=@('This sceptre has three variants.','Существуют три варианта этого скипетра.')[$language]}
    }
    $item=$items[$name]
    if(!$item){return CardFromPage $name $language}
    $lines=@($item.details[$language] -split '\r?\n' | Where-Object {$_})
    $stats=@($lines | Select-Object -Skip 1)
    if(!$stats.Count){
        $stats=@($item.mods.Values | ForEach-Object {$_.text[$language]} | Where-Object {$_} | Select-Object -Unique)
    }
    return @{title=$item.name[$language];base=$lines[0];stats=$stats;lore=$item.description[$language]}
}
$output=[Collections.Generic.List[string]]::new()
$names=Get-Content (Join-Path $directory 'inventory.tsv') | ForEach-Object {
    if($_ -cmatch '^catalog/[^/]+/([^\t]+)\t'){$Matches[1]}
}
foreach($name in $names){
    $output.Add('@'+$name.ToLowerInvariant())
    foreach($language in 1,0){
        $card=ReferenceCard $name $language
        if(!$card.title -or !$card.base -or !$card.stats -or !$card.lore){throw "Incomplete reference card: $name ($language)"}
        $output.Add(('%ru','%en')[[int](!$language)])
        $output.Add('='+$card.title)
        $output.Add(':'+$card.base)
        foreach($line in $card.stats){if($line){$output.Add('+'+(($line -replace '\s+',' ').Trim()))}}
        $output.Add('~'+(($card.lore -replace '\s+',' ').Trim()))
    }
}
[IO.File]::WriteAllLines((Join-Path $directory 'unique-cards.txt'),$output,[Text.UTF8Encoding]::new($false))
"Built $($names.Count) reference cards"
