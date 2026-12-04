#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pc/cliopts.h"

void game_exit(void) { exit(0); }
#define PARSE(args) parse_cli_opts(sizeof(args) / sizeof((args)[0]), (args))

int main(void) {
    char *defaults[] = {"game"}; PARSE(defaults);
    assert(!gCLIOpts.NoFont && !gCLIOpts.FontFile[0]);
    char *spaces[] = {"game", "--font", "/tmp/Regular Font.ttf"}; PARSE(spaces);
    assert(!gCLIOpts.NoFont && !strcmp(gCLIOpts.FontFile,"/tmp/Regular Font.ttf"));
    char *disable[] = {"game", "--font", "a.ttf", "--no-font"}; PARSE(disable);
    assert(gCLIOpts.NoFont && !gCLIOpts.FontFile[0]);
    char *enable[] = {"game", "--no-font", "--font", "b.otf"}; PARSE(enable);
    assert(!gCLIOpts.NoFont && !strcmp(gCLIOpts.FontFile,"b.otf"));
    char *missing[] = {"game", "--font"}; PARSE(missing);
    assert(!gCLIOpts.NoFont && !gCLIOpts.FontFile[0]);
    char *flag[] = {"game", "--font", "--skip-intro"}; PARSE(flag);
    assert(gCLIOpts.SkipIntro && !gCLIOpts.FontFile[0]);
    char *both[] = {"game", "--font", "a.ttf", "--font", "--no-font"}; PARSE(both);
    assert(gCLIOpts.NoFont && !gCLIOpts.FontFile[0]);
    char longpath[SYS_MAX_PATH+1];
    memset(longpath,'x',SYS_MAX_PATH); longpath[SYS_MAX_PATH]=0;
    char *longargs[] = {"game", "--no-font", "--font", longpath}; PARSE(longargs);
    assert(gCLIOpts.NoFont && !gCLIOpts.FontFile[0]);
    puts("font CLI options: PASS (missing/long argument diagnostics above are expected)");
    return 0;
}
