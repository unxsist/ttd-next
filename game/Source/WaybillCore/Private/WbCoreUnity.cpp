// The whole simulation core as one translation unit (docs/core/api.md, "In Unreal").
// Nothing else belongs in this file, and the module keeps bUseUnity = false so that Unreal
// never merges it with a file that includes engine headers.
#include "wb_core_unity.cpp"
