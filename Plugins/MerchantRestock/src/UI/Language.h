#pragma once
#include "../Core/Listing.h"
#include <map>

namespace merchant {
struct Message {
    std::string en, ru;
    Message() = default;
    Message(std::string common) : en(common), ru(std::move(common)) {}
    Message(const char* common) : Message(std::string(common)) {}
    Message(std::string english, std::string russian) : en(std::move(english)), ru(std::move(russian)) {}
    const std::string& get(bool russian) const {
        return russian ? ru : en;
    }
    bool empty() const {
        return en.empty() && ru.empty();
    }
    void clear() {
        en.clear();
        ru.clear();
    }
    friend Message operator+(const Message& a, const Message& b) {
        return {a.en + b.en, a.ru + b.ru};
    }
};
inline const char* tr(bool russian, const char* en, const char* ru) {
    return russian ? ru : en;
}
inline std::string currencyName(const std::string& name, bool russian) {
    if (!russian)
        return name;
    static const std::map<std::string, std::string> names = {{"Chaos Orb", "Сфера хаоса"},
                                                             {"Divine Orb", "Божественная сфера"},
                                                             {"Exalted Orb", "Сфера возвышения"},
                                                             {"Orb of Alchemy", "Сфера алхимии"},
                                                             {"Regal Orb", "Сфера царей"},
                                                             {"Orb of Annulment", "Сфера отмены"},
                                                             {"Vaal Orb", "Сфера Ваал"},
                                                             {"Orb of Transmutation", "Сфера превращения"},
                                                             {"Orb of Augmentation", "Сфера усиления"},
                                                             {"Orb of Chance", "Сфера удачи"},
                                                             {"Mirror of Kalandra", "Зеркало Каландры"}};
    if (auto it = names.find(name); it != names.end())
        return it->second;
    for (const auto& [prefix, translation] :
         {std::pair{"Greater ", "Большая "}, std::pair{"Perfect ", "Совершенная "}}) {
        if (!name.starts_with(prefix))
            continue;
        const auto it = names.find(name.substr(std::char_traits<char>::length(prefix)));
        if (it != names.end() && it->second.starts_with("Сфера "))
            return translation + std::string("сфера ") + it->second.substr(std::string("Сфера ").size());
    }
    return name;
}
inline std::string priceLabel(const market::Price& p, bool russian) {
    if (!russian)
        return market::show(p);
    return p.amount ? market::amountText(p.amount) + " " + currencyName(p.currency, true) : "—";
}
inline Message priceMessage(const market::Price& p) {
    return {priceLabel(p, false), priceLabel(p, true)};
}
inline std::string quoteLabel(std::string quote, bool russian) {
    if (russian)
        for (const auto& [en, ru] :
             {std::pair{" Divine", " бож."}, std::pair{" Chaos", " хаос"}, std::pair{" Exalted", " возв."}}) {
            for (auto pos = quote.find(en); pos != quote.npos;
                 pos = quote.find(en, pos + std::char_traits<char>::length(ru)))
                quote.replace(pos, std::char_traits<char>::length(en), ru);
        }
    return quote;
}
}
