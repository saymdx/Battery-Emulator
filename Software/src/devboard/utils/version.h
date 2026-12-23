#pragma once

// The build script (tools/identify_build.py) generates version_autogen.h
// with raw GIT_* / GITHUB_* defines. BUILD_VERSION is assembled below.

#if __has_include("version_autogen.h")
#include "version_autogen.h"
#endif

// The upstream release this code is based on. Only for a checkout without any tags, which would not
// know its version otherwise. Raise it when a newer upstream release is merged.
#if !defined(GIT_ANCESTOR_TAG)
#define GIT_ANCESTOR_TAG "v13.8.0"
#endif

#if defined(GIT_TAG)
#define BUILD_VERSION GIT_TAG

#elif defined(GIT_ANCESTOR_TAG) && defined(GIT_SHORT_SHA)
#if defined(GITHUB_PR) && defined(GITHUB_PR_HEAD_SHORT_SHA)
#define BUILD_VERSION GIT_ANCESTOR_TAG "dev-" GITHUB_PR_HEAD_SHORT_SHA " (#" GITHUB_PR ")"
#elif defined(GIT_BRANCH)
#define BUILD_VERSION GIT_ANCESTOR_TAG "dev-" GIT_SHORT_SHA " (" GIT_BRANCH ")"
#else
#define BUILD_VERSION GIT_ANCESTOR_TAG "dev-" GIT_SHORT_SHA
#endif

#else
#define BUILD_VERSION "unknown"
#endif

// The same for the main page: "v13.8.0-lite.1" for a release, "v13.8.0-lite.1+" for anything after it
#if defined(GIT_TAG)
#define BUILD_VERSION_SHORT GIT_TAG
#define BUILD_VERSION_NOTE ""
#else
#define BUILD_VERSION_SHORT GIT_ANCESTOR_TAG "+"
#define BUILD_VERSION_NOTE " · тест"
#endif

#if defined(GIT_DATE) && defined(GIT_SHORT_SHA)
#define BUILD_COMMIT GIT_DATE ", " GIT_SHORT_SHA
#else
#define BUILD_COMMIT "невідомо"
#endif

// Where the files and the source code of exactly this version are
#if !defined(GITHUB_ORG) || !defined(GITHUB_REPO)
#define BUILD_URL ""
#elif defined(GIT_TAG)
#define BUILD_URL "https://github.com/" GITHUB_ORG "/" GITHUB_REPO "/releases/tag/" GIT_TAG
#elif defined(GIT_SHA)
#define BUILD_URL "https://github.com/" GITHUB_ORG "/" GITHUB_REPO "/tree/" GIT_SHA
#else
#define BUILD_URL "https://github.com/" GITHUB_ORG "/" GITHUB_REPO
#endif
