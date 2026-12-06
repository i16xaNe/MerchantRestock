#include "NinjaPrices.h"
#include "JsonFile.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <format>
#include <limits>
#include <cmath>
#include <algorithm>

namespace merchant {
using namespace winrt::Windows::Data::Json;
static std::string lower(std::string s){
    for(char& c:s)if(c>='A' && c<='Z')c=char(c+('a'-'A'));
    return s;
}
static std::string field(const JsonObject& item,const wchar_t* name){
    return winrt::to_string(item.GetNamedString(name,L""));
}
std::filesystem::path fixerPricesDirectory(){
    wchar_t exe[32768];
    const auto length=GetModuleFileNameW(nullptr,exe,32768);
    if(!length || length>=32768)return {};
    return std::filesystem::path(exe).parent_path()/L"Configs/prices";
}
namespace {
std::pair<std::string,std::string> readLeague(const IJsonObjectStatics& objects,const std::filesystem::path& directory){
    const auto config=objects.Parse(winrt::to_hstring(readJsonText(directory/"config.json")));
    return {field(config,L"league"),field(config,L"leagueValue")};
}
}
std::string NinjaPrices::configuredLeague(const std::filesystem::path& directory){
    JsonApartment apartment;
    if(!apartment.ready() || directory.empty())return {};
    try{return readLeague(winrt::get_activation_factory<IJsonObjectStatics>(L"Windows.Data.Json.JsonObject"),directory).second;}
    catch(const winrt::hresult_error&){return {};}
}
NinjaPrices NinjaPrices::load(const std::filesystem::path& directory){
    if(directory.empty())return {};
    JsonApartment apartment;
    if(!apartment.ready())return {};
    try{
        const auto objects=winrt::get_activation_factory<IJsonObjectStatics>(L"Windows.Data.Json.JsonObject");
        auto [slug,name]=readLeague(objects,directory);
        if(slug.empty() || slug.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=slug.npos)return {};
        const auto snapshot=objects.Parse(winrt::to_hstring(readJsonText(directory/"snapshots"/"ninja"/(slug+".json"))));
        if(field(snapshot,L"source")!="poe.ninja" || name.empty() || lower(field(snapshot,L"league"))!=lower(name))return {};
        NinjaPrices prices;prices.league=name;prices.generatedAt=field(snapshot,L"generatedAt");
        for(const auto& entry:snapshot.GetNamedObject(L"items")){
            const auto item=entry.Value().GetObject();
            const auto value=item.GetNamedNumber(L"chaos",0);
            if(!std::isfinite(value) || value<=0)continue;
            const auto key=lower(winrt::to_string(entry.Key()));
            if(field(item,L"category")=="currency")prices.currencies[key]=value;
            else if(auto base=lower(field(item,L"basetype"));!base.empty()){
                const auto uniqueName=key.ends_with(" "+base)?key.substr(0,key.size()-base.size()-1):key;
                if(uniqueName.empty() || uniqueName==base)continue;
                auto [summary,first]=prices.uniquePrices.try_emplace(uniqueName,UniquePriceRange{field(item,L"category"),value,value});
                if(!first){
                    summary->second.low=std::min(summary->second.low,value);
                    summary->second.high=std::max(summary->second.high,value);
                }
                UniqueQuote quote{uniqueName,value};
                prices.items.insert_or_assign(key,quote);
                prices.items.try_emplace(uniqueName+" "+base,quote);
            }
        }
        prices.currencies["chaos orb"]=1;
        for(auto [key,label]:{std::pair{L"divineInChaos","divine orb"},std::pair{L"exaltedInChaos","exalted orb"}}){
            const auto rate=snapshot.GetNamedNumber(key,0);
            if(std::isfinite(rate) && rate>0)prices.currencies[label]=rate;
        }
        return prices;
    }catch(const winrt::hresult_error&){return {};}
}
std::string NinjaPrices::displayPrice(double lowChaos,double highChaos) const{
    if(!std::isfinite(lowChaos) || lowChaos<=0)return "—";
    auto amount=[&](double chaos){
        const char* unit="Chaos";
        const auto divine=currencies.find("divine orb");
        const auto exalt=currencies.find("exalted orb");
        if(divine!=currencies.end() && divine->second>0 && chaos>=divine->second){
            chaos/=divine->second;unit="Divine";
        }else if(chaos<1 && exalt!=currencies.end() && exalt->second>0){
            chaos/=exalt->second;unit="Exalted";
        }
        std::string digits;
        if(chaos<0.01)digits=std::format("{:.3g}",chaos);
        else{
            digits=std::format("{:.2f}",chaos);
            while(digits.ends_with('0'))digits.pop_back();
            if(digits.ends_with('.'))digits.pop_back();
        }
        return std::pair{digits,std::string(unit)};
    };
    auto [first,unit]=amount(lowChaos);
    if(std::isfinite(highChaos) && highChaos>lowChaos){
        const auto [last,lastUnit]=amount(highChaos);
        if(lastUnit!=unit)return first+" "+unit+" – "+last+" "+lastUnit;
        if(first!=last)return first+" – "+last+" "+unit;
    }
    return first+" "+unit;
}
bool NinjaPrices::matchesUniqueBase(const market::Lot& item,const std::string& englishName) const{
    const auto base=lower(item.base);
    if(base.empty() || items.empty())return false;
    for(const auto* name:{&item.name,&englishName}){
        const auto key=lower(*name);
        if(!key.empty() && key!=base && items.contains(key+" "+base))return true;
    }
    return false;
}
const UniqueQuote* NinjaPrices::findUnique(const market::Lot& item,const std::string& copiedName,const std::string& englishName) const{
    const auto base=lower(item.base);
    for(const auto& name:{copiedName,item.name,englishName}){
        const auto key=lower(name);
        if(key.empty() || key==base)continue;
        auto found=items.find(key+" "+base);
        if(found==items.end())found=items.find(key);
        if(found!=items.end())return &found->second;
    }
    return nullptr;
}
std::optional<NinjaAdvice> ninjaAdvice(const NinjaPrices& prices,int rarity,const std::string& englishName,
        const market::Lot& item,const std::string& copiedName,const market::Price& listed,int floor,bool unidentified,const std::set<std::string>& excluded){
    if(rarity!=3 || prices.items.empty())return {};
    const auto unit=prices.currencies.find(lower(listed.currency));

    const auto* entry=prices.findUnique(item,copiedName,englishName);
    if(!entry || excluded.contains(entry->name))return {};
    const double quote=entry->chaos;
    const double current=unit==prices.currencies.end()?0.0:listed.amount*unit->second;
    const bool aboveMarket=current>quote*(1+1e-6);
    if(quote<=0 || (!unidentified && !aboveMarket))return {};
    NinjaAdvice advice{quote,false,{}};
    double best=std::numeric_limits<double>::infinity();
    for(const auto& currency:{listed.currency,std::string("Divine Orb"),std::string("Chaos Orb"),std::string("Exalted Orb")}){
        auto it=prices.currencies.find(lower(currency));if(it==prices.currencies.end())continue;
        const double count=std::max(double(std::max(1,floor)),std::round(quote/it->second));
        if(count>std::numeric_limits<int>::max() || (!unidentified && count*it->second>=current*(1-1e-6)))continue;
        const double error=std::abs(quote-count*it->second);
        if(error+quote*1e-6<best){best=error;advice.target=market::Price{int(count),currency};advice.canLower=aboveMarket && count*it->second<current*(1-1e-6);}
    }
    return advice;
}
}
