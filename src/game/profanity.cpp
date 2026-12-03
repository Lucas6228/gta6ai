#include "game/profanity.h"

#include <algorithm>
#include <cctype>
#include <vector>

#include "game/math.h"

namespace g6 {

namespace {

const std::vector<std::string> NAME_STRONG = {
    "motherfuck", "fuck", "shit", "bitch", "cunt", "whore", "slut", "faggot",
    "nigger", "nigga", "retard", "bastard", "asshole", "dumbass", "jackass",
    "bullshit", "twat", "wanker", "bollock", "prick", "douche", "dildo", "porn",
    "hentai", "nipple", "scrotum", "testicle", "orgasm", "blowjob", "handjob",
    "cumshot", "jizz", "spastic", "tranny", "nazi", "kike", "chink", "pedo",
    "rapist", "dick", "cock", "pussy", "spic"};

// Chat permits ordinary profanity but still blocks common identity-based slurs.
// Keep this separate from the stricter player-name filter above.
const std::vector<std::string> CHAT_BLOCKED_STRONG = {
    "nigger", "nigga", "faggot", "fag", "dyke", "tranny", "retard",
    "spastic", "chink", "gook", "spic", "kike", "wetback", "beaner",
    "coon", "paki", "raghead", "towelhead", "jigaboo", "sambo", "darkie",
    "redskin"};

const std::vector<std::string> NAME_EXACT = {
    "ass", "arse", "cum", "anal", "tit", "tits", "titties", "boob", "boobs",
    "balls", "piss", "crap", "damn", "dammit", "damnit", "hell", "sex", "suck",
    "hoe", "penis", "vagina", "semen", "anus", "turd", "wank", "knob", "minge",
    "bugger", "bollocks", "shag", "tosser", "goddamn", "wtf", "stfu"};

const std::vector<std::string> NAME_SAFE = {
    "scunthorpe", "scunthorpes", "cassie", "cassidy", "classic", "classify",
    "classroom", "class", "assassin", "assassinate", "grass", "grasshopper",
    "bass", "bassist", "pass", "passage", "passenger", "passion", "passive",
    "massive", "massage", "mass", "assorted", "assist", "assume", "assure",
    "asset", "assess", "essay", "essex", "sussex", "middlesex", "cocktail",
    "peacock", "hancock", "cockpit", "cockatoo", "shuttlecock", "cucumber",
    "accumulate", "accumulation", "document", "documentary", "circumference",
    "modicum", "succumb", "incumbent", "recumbent", "encumber", "cumbersome",
    "cumberland", "cumbria", "cummings", "cumberbatch", "titan", "titanic",
    "title", "titled", "titrate", "analysis", "analyst", "analytics", "analog",
    "analogue", "canal", "banal", "peninsula", "therapist", "therapists",
    "therapeutic", "therapy", "dickens", "dickinson", "dickerson", "dickson",
    "shiitake", "shitake", "scrap", "scrape", "drape", "grape", "grapes",
    "grapefruit", "trapeze", "retardant", "retardants", "pedometer", "spicy",
    "spices", "auspicious", "conspicuous", "suspicious", "janus", "sexton",
    "swank", "swanky", "prickle", "prickly", "pakistan", "pakistani", "tycoon"};

const std::vector<std::string> EXACT_SUFFIXES = {
    "s", "es", "er", "ers", "ing", "ed", "y", "ies", "z",
    "hole", "holes", "head", "heads", "face", "bag", "wad",
    "stick", "stain"};

char leetChar(char ch) {
  switch (ch) {
    case '0': return 'o';
    case '1': return 'i';
    case '2': return 'z';
    case '3': return 'e';
    case '4': return 'a';
    case '5': return 's';
    case '6': return 'g';
    case '7': return 't';
    case '8': return 'b';
    case '9': return 'g';
    case '$': return 's';
    case '!': return 'i';
    case '|': return 'i';
    case '+': return 't';
    default: return 0;
  }
}

std::string nameNorm(const std::string& raw, int mode) {
  std::string s = toLowerAscii(raw);
  std::string out;
  out.reserve(s.size());
  for (char ch : s) {
    if (ch == '@') {
      out += (mode == 1) ? 'u' : 'a';
    } else if (ch == '*') {
      if (mode == 2) out += 'i';
      else if (mode == 3) out += 'u';
    } else if (char l = leetChar(ch)) {
      out += l;
    } else if (ch >= 'a' && ch <= 'z') {
      out += ch;
    }
  }
  return out;
}

std::string replaceAll(std::string s, const std::string& what, const std::string& with) {
  if (what.empty()) return s;
  size_t pos = 0;
  while ((pos = s.find(what, pos)) != std::string::npos) {
    s.replace(pos, what.size(), with);
    pos += with.size();
  }
  return s;
}

bool nameExactHit(const std::string& tok) {
  if (tok.empty()) return false;
  for (const auto& w : NAME_EXACT) {
    if (tok == w) return true;
    if (tok.size() > w.size() && tok.compare(0, w.size(), w) == 0) {
      std::string rest = tok.substr(w.size());
      if (std::find(EXACT_SUFFIXES.begin(), EXACT_SUFFIXES.end(), rest) != EXACT_SUFFIXES.end())
        return true;
    }
  }
  return false;
}

bool isBlockedChatText(const std::string& raw) {
  const std::string src = toLowerAscii(raw);
  for (int mode = 0; mode < 4; mode++) {
    std::string cleaned = nameNorm(src, mode);
    for (const auto& safe : NAME_SAFE) cleaned = replaceAll(cleaned, safe, " ");
    for (const auto& slur : CHAT_BLOCKED_STRONG) {
      if (cleaned.find(slur) != std::string::npos) return true;
    }
  }
  return false;
}

std::vector<std::string> splitChatTokens(const std::string& src) {
  std::vector<std::string> toks;
  std::string cur;
  auto flush = [&]() {
    if (!cur.empty()) {
      toks.push_back(cur);
      cur.clear();
    }
  };
  for (char ch : src) {
    bool keep = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '@' || ch == '$' ||
                ch == '!' || ch == '|' || ch == '+' || ch == '*';
    if (keep) cur += ch;
    else flush();
  }
  flush();
  return toks;
}

std::string collapseSpaces(const std::string& s) {
  std::string out;
  bool lastSpace = false;
  for (char c : s) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      if (!lastSpace) out += ' ';
      lastSpace = true;
    } else {
      out += c;
      lastSpace = false;
    }
  }
  return trimAscii(out);
}

}  // namespace

std::string maskName(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) out += (c == ' ') ? ' ' : '*';
  return out;
}

bool isProfaneText(const std::string& raw) {
  std::string src = toLowerAscii(raw);
  std::vector<std::string> toks = splitChatTokens(src);

  for (int mode = 0; mode < 4; mode++) {
    std::string cleaned = nameNorm(src, mode);
    for (const auto& safe : NAME_SAFE) cleaned = replaceAll(cleaned, safe, " ");
    for (const auto& strong : NAME_STRONG) {
      if (cleaned.find(strong) != std::string::npos) return true;
    }
    if (std::find(NAME_EXACT.begin(), NAME_EXACT.end(), cleaned) != NAME_EXACT.end()) return true;
    for (const auto& tok : toks) {
      if (nameExactHit(nameNorm(tok, mode))) return true;
    }
  }
  return false;
}

std::string sanitizeName(const std::string& raw, const std::string& fallback) {
  std::string fb = fallback.empty() ? "PLAYER" : fallback;
  std::string src = raw.substr(0, 40);

  // Already-masked names stay masked instead of being stripped to the fallback.
  bool anyAlnum = false;
  for (char c : src) {
    unsigned char u = (unsigned char)c;
    if (std::isalnum(u)) {
      anyAlnum = true;
      break;
    }
  }
  std::string trimmed = trimAscii(src);
  if (!trimmed.empty() && !anyAlnum) {
    std::string t = collapseSpaces(src);
    return t.substr(0, 14);
  }

  std::string base;
  for (char c : src) {
    unsigned char u = (unsigned char)c;
    if (std::isalnum(u) || c == '_' || c == ' ' || c == '-' || c == '.') base += c;
  }
  base = collapseSpaces(base);
  if (base.size() > 14) base = base.substr(0, 14);
  if (base.empty()) base = fb;
  return isProfaneText(src) ? maskName(base) : base;
}

std::string sanitizeChat(const std::string& raw) {
  std::string s;
  s.reserve(raw.size());
  for (char c : raw) {
    unsigned char u = (unsigned char)c;
    if (u < 0x20 || u == 0x7f) s += ' ';
    else s += c;
  }
  s = collapseSpaces(s);
  if (s.size() > 80) s = s.substr(0, 80);
  if (s.empty()) return "";
  // Check the full message so spacing or punctuation cannot split a slur apart.
  if (isBlockedChatText(s)) {
    // Mask only the offending words, so ordinary text in the same message is
    // still readable. If the slur was split across words, mask everything.
    std::string out;
    bool masked = false;
    size_t pos = 0;
    while (pos <= s.size()) {
      size_t sp = s.find(' ', pos);
      if (sp == std::string::npos) sp = s.size();
      std::string tok = s.substr(pos, sp - pos);
      if (!tok.empty() && isBlockedChatText(tok)) {
        out += maskName(tok);
        masked = true;
      } else {
        out += tok;
      }
      if (sp < s.size()) out += ' ';
      if (sp == s.size()) break;
      pos = sp + 1;
    }
    return masked ? out : maskName(s);
  }
  return s;
}

}  // namespace g6
