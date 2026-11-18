#include <windows.h>
#include <algorithm>
#include <string>
#include <vector>
#include "Define.h"
#include "d2h_module.hpp"
#include "d2ptrs.h"
#include "D2CallStub.hpp"
#include "d2vars.h"
#include "D2Utils.hpp"
#include "D2Item.hpp"
#include "KeyModule.hpp"
#include "Event.hpp"
#include "TransmuteModule.hpp"
#include "hotkey.hpp"
#include "log.h"
#include "macros.hpp"
#include "cConfigLoader.hpp"
#include "strutils.hpp"

// Cube transmute hotkey.
//
// The key moved from [helper.key] transmute to [helper.transmute] so the
// keep-safe rules can live next to it:
//
//   [helper.transmute]
//   enable = true
//   key = space
//   keepSafe = false
//   keepSafeStats = cm3:188|39,14&41,14|22,10
//   keepSafeMod = shift
//
// keepSafe protects items already in the cube: while one of them matches a
// keepSafeStats rule, the plain key does nothing and the key combined with
// keepSafeMod is required.  keepSafeMod may be empty, in which case the
// player falls back to the cube's own transmute button.
namespace {

// keepSafeStats grammar. Entries are separated by '$' because ';' would
// start an .ini comment:
//
//   <code>:<clause>[|<clause>...]                    clauses are OR'ed
//   <clause> = <stat>[@<param>][,<min>][&<stat>...]  conditions are AND'ed
//
//   <code> may contain '*': cm* covers cm1/cm2/cm3, * covers every item
//   <stat>          the item has that stat, whatever the value
//   <stat>@<param>  same, restricted to one stat layer.  For oskill
//                   (stat 97 = item_nonclassskill) param is the skill id
//                   from Skills.txt; for 107 it is the class and for 188
//                   the skill tab.
//   <stat>,<min>    the item's total value of that stat is >= min
//
// Example: cm3:188|39,14&41,14|22,10
//   a grand charm with stat 188, or fire resist >= 14 and light resist
//   >= 14, or max damage >= 10.
struct StatCondition {
    int         stat;
    int         param;          // stat layer, < 0: any param
    int         minValue;       // < 0: only requires the stat to exist
};

struct KeepSafeClause {
    std::vector<StatCondition>  conditions;
};

struct KeepSafeRule {
    DWORD       code;           // packed code, 0 when the pattern has '*'
    bool        hasWildcard;
    std::string pattern;        // lower cased item code pattern
    std::vector<KeepSafeClause> clauses;
};

struct TransmuteConfig {
    bool        enabled = true;
    uint32_t    key = Hotkey::Invalid;
    bool        keepSafe = false;
    uint32_t    keepSafeMod = Hotkey::Invalid;
    std::vector<KeepSafeRule>   keepSafeRules;
};

static const size_t     MaxKeepSafeRules = 64;
static const size_t     MaxKeepSafeClauses = 16;
static const size_t     MaxKeepSafeConditions = 16;

// D2 game message color, same numbering as BH TextColor (Green = 2).
static const int        MessageColorGreen = 2;

static TransmuteConfig  gConfig;
static DWORD            gLastMouseDown;

static void             codeToString(DWORD code, char text[5])
{
    D2Item::txtCodeToString(code, text);

    int     len = 0;
    while (len < 4 && text[len] != '\0') {
        len += 1;
    }
    while (len > 0 && text[len - 1] == ' ') {
        len -= 1;
    }
    text[len] = '\0';
}

// '*' matches any sequence, so `cm*` covers cm1/cm2/cm3 and `*` any item.
static bool             wildcardMatch(const char * pattern, const char * text)
{
    const char *    star = nullptr;
    const char *    resume = nullptr;

    while (*text != '\0') {
        if (*pattern == '*') {
            star = pattern;
            pattern += 1;
            resume = text;
        } else if (*pattern == *text) {
            pattern += 1;
            text += 1;
        } else if (star != nullptr) {
            pattern = star + 1;
            resume += 1;
            text = resume;
        } else {
            return false;
        }
    }
    while (*pattern == '*') {
        pattern += 1;
    }
    return *pattern == '\0';
}

static bool             evaluateKeepSafeRule(StatList * statList, const KeepSafeRule& rule)
{
    auto        stats = (const StatEx *)statList->sBaseStat.pStat;
    int         count = statList->sBaseStat.wStats;

    for (auto& clause: rule.clauses) {
        bool    matched = true;

        for (auto& cond: clause.conditions) {
            long long   total = 0;
            bool        present = false;

            for (int i = 0; i < count; i += 1) {
                if (stats[i].wStatId != cond.stat) {
                    continue;
                }
                if (cond.param >= 0 && stats[i].wParam != cond.param) {
                    continue;
                }
                present = true;
                total += (long long)(int32_t)stats[i].dwStatValue;
            }

            if (cond.minValue < 0) {
                if (!present) {
                    matched = false;
                    break;
                }
            } else if (!present || total < cond.minValue) {
                matched = false;
                break;
            }
        }

        if (matched) {
            return true;
        }
    }
    return false;
}

static bool             cubeHasKeepSafeItem()
{
    if (!gConfig.keepSafe || gConfig.keepSafeRules.empty()) {
        return false;
    }
    if (PLAYER == nullptr || PLAYER->pInventory == nullptr) {
        return false;
    }

    for (UnitAny * item = D2GetFirstItemInInv(PLAYER->pInventory);
         item != nullptr;
         item = D2GetNextItemInInv(item)) {
        D2Item      d2item(item);

        if (d2item.storage() != StorageCube) {
            continue;
        }

        DWORD       code = d2item.code();
        if (code == 0) {
            continue;
        }

        // Rules with the same code are merged while parsing, so the single
        // walk below both finds the rule and evaluates it; the item stat list
        // is fetched at most once.
        StatList *  statList = nullptr;
        char        codeText[5] = { 0 };
        bool        codeTextReady = false;

        for (auto& rule: gConfig.keepSafeRules) {
            bool        codeMatched;
            if (rule.hasWildcard) {
                if (!codeTextReady) {
                    codeToString(code, codeText);
                    codeTextReady = true;
                }
                codeMatched = wildcardMatch(rule.pattern.c_str(), codeText);
            } else {
                codeMatched = rule.code == code;
            }
            if (!codeMatched) {
                continue;
            }
            if (statList == nullptr) {
                statList = D2GetItemStatList(item, 0x40);
                if (statList == nullptr) {
                    break;
                }
            }
            if (evaluateKeepSafeRule(statList, rule)) {
                log_verbose("Transmute: keep safe item %u (0x%x) matches rule\n",
                            item->dwUnitId, code);
                return true;
            }
        }
    }
    return false;
}

static void             showKeepSafeHint()
{
    wchar_t     message[] = L"物品已被保护。";

    D2ShowGameMessage(message, MessageColorGreen);
}

static bool             doTransmute(bool bypassKeepSafe)
{
    if (!gConfig.enabled) {
        return false;
    }
    if (PLAYER == nullptr || PLAYER->pInventory == nullptr) {
        return false;
    }
    if (GetTickCount() - gLastMouseDown < 100) {
        log_verbose("Transmute: mouse button pressed recently\n");
        return false;
    }
    DWORD v = D2CheckUiStatus(UIVAR_CUBE);

    log_verbose("CUBE is open: %d\n", v);
    if (v == 0) {
        return false;
    }
    UnitAny * item = PLAYER->pInventory->pCursorItem;
    if (item != nullptr) {
        D2Util::showVerbose(L"Some Item On HAND!");
        return false;
    }
    if (!bypassKeepSafe && cubeHasKeepSafeItem()) {
        log_verbose("Transmute: keep safe item in cube, press with keepSafeMod\n");
        showKeepSafeHint();
        // Swallow the key so the plain key does nothing at all.
        return true;
    }
    D2Transmute();
    return true;
}

static bool             transmuteHotkey(HotkeyConfig * config)
{
    return doTransmute(config->ctx != nullptr);
}

static bool             parseKeepSafeCondition(std::string text, StatCondition& cond)
{
    helper::trim(text);
    if (text.empty()) {
        return false;
    }

    bool        ok;
    auto        at = text.find('@');
    auto        comma = text.find(',');
    cond.param = -1;
    cond.minValue = -1;

    // Forms: <stat> | <stat>,<min> | <stat>@<param> | <stat>@<param>,<min>
    if (at != std::string::npos) {
        if (comma != std::string::npos && comma < at) {
            return false;
        }

        std::string statStr = text.substr(0, at);
        std::string paramStr = text.substr(at + 1, comma == std::string::npos
                                                        ? std::string::npos
                                                        : comma - at - 1);
        helper::trim(statStr);
        helper::trim(paramStr);
        if (statStr.empty() || paramStr.empty()) {
            return false;
        }

        int     stat = helper::toInt(statStr, &ok);
        if (!ok || stat < 0 || stat > 0xFFFF) {
            return false;
        }
        int     param = helper::toInt(paramStr, &ok);
        if (!ok || param < 0 || param > 0xFFFF) {
            return false;
        }
        cond.stat = stat;
        cond.param = param;
    } else {
        std::string statStr = text.substr(0, comma);
        helper::trim(statStr);
        if (statStr.empty()) {
            return false;
        }

        int     stat = helper::toInt(statStr, &ok);
        if (!ok || stat < 0 || stat > 0xFFFF) {
            return false;
        }
        cond.stat = stat;
    }

    if (comma == std::string::npos) {
        return true;
    }

    std::string minStr = text.substr(comma + 1);
    helper::trim(minStr);
    if (minStr.empty()) {
        return false;
    }
    int         minValue = helper::toInt(minStr, &ok);
    if (!ok || minValue < 0) {
        return false;
    }
    cond.minValue = minValue;
    return true;
}

static bool             parseKeepSafeRule(const std::string& entry, KeepSafeRule& rule)
{
    auto        colon = entry.find(':');
    if (colon == std::string::npos) {
        log_warn("Transmute: keepSafeStats entry '%s' needs 'code:stat[,min]...'\n",
                 entry.c_str());
        return false;
    }

    std::string codeStr = entry.substr(0, colon);
    std::string expr = entry.substr(colon + 1);
    helper::trim(codeStr);
    helper::trim(expr);
    std::transform(codeStr.begin(), codeStr.end(), codeStr.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });

    if (codeStr.empty() || codeStr.size() > 4) {
        log_warn("Transmute: bad item code '%s', keepSafeStats entry '%s' ignored\n",
                 codeStr.c_str(), entry.c_str());
        return false;
    }
    if (expr.empty()) {
        log_warn("Transmute: empty keepSafeStats rule for '%s'\n", codeStr.c_str());
        return false;
    }

    std::vector<std::string>    clauseList;
    helper::split(expr, '|', clauseList);
    if (clauseList.size() > MaxKeepSafeClauses) {
        log_warn("Transmute: too many '|' clauses for '%s'\n", codeStr.c_str());
        return false;
    }

    rule = {};
    rule.pattern = codeStr;
    rule.hasWildcard = codeStr.find('*') != std::string::npos;
    rule.code = rule.hasWildcard ? 0 : D2Item::toTxtCode(codeStr.c_str());
    for (auto& clauseStr: clauseList) {
        helper::trim(clauseStr);
        if (clauseStr.empty()) {
            log_warn("Transmute: empty clause in '%s'\n", entry.c_str());
            return false;
        }

        std::vector<std::string>    condList;
        helper::split(clauseStr, '&', condList);
        if (condList.size() > MaxKeepSafeConditions) {
            log_warn("Transmute: too many '&' conditions in '%s'\n", entry.c_str());
            return false;
        }

        KeepSafeClause  clause;
        for (auto& condStr: condList) {
            StatCondition   cond;
            if (!parseKeepSafeCondition(condStr, cond)) {
                log_warn("Transmute: bad condition '%s' in '%s'\n",
                         condStr.c_str(), entry.c_str());
                return false;
            }
            clause.conditions.push_back(cond);
        }
        rule.clauses.push_back(std::move(clause));
    }
    return true;
}

static void             parseKeepSafeStats(const std::string& value)
{
    std::vector<std::string>    entries;

    gConfig.keepSafeRules.clear();
    helper::split(value, '$', entries);
    for (auto& entry: entries) {
        helper::trim(entry);
        if (entry.empty()) {
            continue;
        }

        KeepSafeRule    rule;
        if (!parseKeepSafeRule(entry, rule)) {
            continue;
        }

        // Duplicate codes merge into one rule; every parsed entry only adds
        // clauses, so `cm3:188 $ cm3:22,10` == `cm3:188|22,10`.
        KeepSafeRule *  existing = nullptr;
        for (auto& r: gConfig.keepSafeRules) {
            if (r.pattern == rule.pattern) {
                existing = &r;
                break;
            }
        }

        if (existing != nullptr) {
            if (existing->clauses.size() + rule.clauses.size() > MaxKeepSafeClauses) {
                log_warn("Transmute: too many '|' clauses for '%s', entry ignored\n",
                         entry.c_str());
                continue;
            }
            for (auto& clause: rule.clauses) {
                existing->clauses.push_back(std::move(clause));
            }
            continue;
        }

        if (gConfig.keepSafeRules.size() >= MaxKeepSafeRules) {
            log_warn("Transmute: too many keepSafeStats rules, ignore the rest\n");
            break;
        }
        gConfig.keepSafeRules.push_back(std::move(rule));
    }
}

static void             transmuteLoadConfig()
{
    auto    section = CfgLoad::section("helper.transmute");

    gConfig.enabled = section.loadBool("enable", true);
    auto    keyString = section.loadString("key");
    gConfig.key = Hotkey::parseKey(keyString);

    gConfig.keepSafe = section.loadBool("keepSafe", false);
    gConfig.keepSafeMod = Hotkey::Invalid;
    parseKeepSafeStats(section.loadString("keepSafeStats"));

    if (gConfig.keepSafe) {
        // keepSafeMod is optional: a modifier mask such as shift / ctrl / alt /
        // ctrl+shift. When it is empty the protected key stays blocked and the
        // player has to use the cube's own transmute button to continue.
        std::string modString = section.loadString("keepSafeMod");
        helper::trim(modString);
        if (!modString.empty()) {
            auto    mod = Hotkey::parseKey(modString);
            if (mod != Hotkey::Invalid && Hotkey::isComb(mod)) {
                gConfig.keepSafeMod = mod;
            } else {
                log_warn("Transmute: invalid keepSafeMod '%s', keepSafe disabled\n",
                         modString.c_str());
                gConfig.keepSafe = false;
            }
        } else {
            log_verbose("Transmute: keepSafeMod is empty, protected key is blocked\n");
        }
        if (gConfig.keepSafeRules.empty()) {
            log_warn("Transmute: keepSafe is on but keepSafeStats is empty or invalid\n");
        }
    }

    log_verbose("Transmute: enable %d, key 0x%x, keepSafe %d, mod 0x%x, rules %zu\n",
                gConfig.enabled, gConfig.key, gConfig.keepSafe, gConfig.keepSafeMod,
                gConfig.keepSafeRules.size());

    auto    legacyKey = CfgLoad::section("helper.key").loadString("transmute");
    if (!legacyKey.empty()) {
        log_warn("Transmute: [helper.key] transmute is moved to [helper.transmute] key\n");
    }
}

static void             transmuteRegister()
{
    transmuteLoadConfig();

    if (!gConfig.enabled) {
        return;
    }
    if (gConfig.key == Hotkey::Invalid) {
        log_warn("Transmute: invalid key, transmute disabled\n");
        return;
    }

    keyRegisterHotkey(gConfig.key, transmuteHotkey, nullptr);
    if (gConfig.keepSafe && !gConfig.keepSafeRules.empty()) {
        if (gConfig.keepSafeMod == Hotkey::Invalid) {
            // No bypass key: the cube's own transmute button is the way out.
            log_verbose("Transmute: keepSafe blocks the key, click the cube button to continue\n");
            return;
        }

        uint32_t    safeKey = gConfig.key | gConfig.keepSafeMod;
        if (safeKey != gConfig.key) {
            keyRegisterHotkey(safeKey, transmuteHotkey, reinterpret_cast<void *>(1));
        } else {
            log_warn("Transmute: keepSafeMod is already part of key, keepSafe will block the key\n");
        }
    }
}

static int              transmuteModuleInstall()
{
    Event::add(Event::LeftMouseDown, [](Event::Type, DWORD, DWORD) {
        gLastMouseDown = GetTickCount();
    });

    transmuteRegister();
    return 0;
}

static void             transmuteModuleUninstall()
{
}

static void             transmuteModuleReload()
{
    transmuteRegister();
}

}   // namespace

D2HModule transmuteModule = {
    "Transmute",
    transmuteModuleInstall,
    transmuteModuleUninstall,
    nullptr,
    transmuteModuleReload,
};