/* Only this object needs recompiling when the Git stamp changes. */
#include "build_info.h"
#include "git_branch.h"
#include "git_hash.h"

const char   sbbs_git_branch[] = GIT_BRANCH;
const char   sbbs_git_hash[] = GIT_HASH;
const char   sbbs_git_revision[] = GIT_BRANCH "/" GIT_HASH;
const char   sbbs_git_date[] = GIT_DATE;
const time_t sbbs_git_time = GIT_TIME;
const char   sbbs_compile_date[] = __DATE__;
const char   sbbs_compile_time[] = __TIME__;
