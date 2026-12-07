// Shared-library visibility and static-consumer linkage.
#pragma once

#if defined(_WIN32)
#  if defined(FLAGS_BUILDING_DLL)
#    define FLAGS_API __declspec(dllexport)
#  elif defined(FLAGS_STATIC)
#    define FLAGS_API
#  else
#    define FLAGS_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define FLAGS_API __attribute__((visibility("default")))
#else
#  define FLAGS_API
#endif
