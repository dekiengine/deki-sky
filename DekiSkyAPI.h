#pragma once

// Defines only DEKI_SKY_API. Package headers include this rather than the
// package's entry point.

#ifdef DEKI_EDITOR
#ifdef _WIN32
#ifdef DEKI_SKY_EXPORTS
#define DEKI_SKY_API __declspec(dllexport)
#else
#define DEKI_SKY_API __declspec(dllimport)
#endif
#else
#define DEKI_SKY_API
#endif
#else
#define DEKI_SKY_API
#endif
