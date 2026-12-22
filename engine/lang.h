/* Languages: 0 English, 1 Russian, 2 Ukrainian, 3 Slovak. Text in the program is UTF-8.
   T("English text") gives the same text in the chosen language, or the English text if there is no translation. */
static int lang;
#include "lang_data.h"
static const char *T(const char *s){
    if(!lang || !s || !s[0]) return s;
    for(int i=0;i<NTR;i++){
        const char *e=TR[i][0];
        if(e[0]!=s[0]) continue;
        int k=0; while(e[k] && e[k]==s[k]) k++;
        if(!e[k] && !s[k]) return TR[i][lang];
    }
    return s;
}
