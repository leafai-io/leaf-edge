#include "ISetupModule.h"

String ISetupModule::textToken(const String& s, int idx) {
    int start = 0, found = 0;
    for (int i = 0; i <= (int)s.length(); i++) {
        bool end = (i == (int)s.length() || s[i] == ' ');
        if (end && i > start) {
            if (found == idx) return s.substring(start, i);
            found++;
            start = i + 1;
        } else if (s[i] == ' ') {
            start = i + 1;
        }
    }
    return "";
}

String ISetupModule::textRemainder(const String& s, int skip) {
    int  found   = 0;
    bool inToken = false;
    for (int i = 0; i < (int)s.length(); i++) {
        if (s[i] != ' ' && !inToken) {
            inToken = true;
            if (found == skip) return s.substring(i);
        } else if (s[i] == ' ' && inToken) {
            inToken = false;
            found++;
        }
    }
    return "";
}
