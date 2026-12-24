/* Revision of the individual program or server library being built. */
#ifndef SBBS_BUILD_INFO_H
#define SBBS_BUILD_INFO_H

#ifdef SBBS_BUILD_INFO_OBJECT
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const char sbbs_git_branch[];
extern const char sbbs_git_hash[];
extern const char sbbs_git_revision[];
extern const char sbbs_git_date[];
extern const time_t sbbs_git_time;
extern const char sbbs_compile_date[];
extern const char sbbs_compile_time[];

#ifdef __cplusplus
}
#endif
#else
/* Projects that don't link build_info.o still supply the generated headers. */
#include "git_branch.h"
#include "git_hash.h"
#define sbbs_git_branch    GIT_BRANCH
#define sbbs_git_hash      GIT_HASH
#define sbbs_git_revision  GIT_BRANCH "/" GIT_HASH
#define sbbs_git_date      GIT_DATE
#define sbbs_git_time      GIT_TIME
#define sbbs_compile_date  __DATE__
#define sbbs_compile_time  __TIME__
#endif

#endif
