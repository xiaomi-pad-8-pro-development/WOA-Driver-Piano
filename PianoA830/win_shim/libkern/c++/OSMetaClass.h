#pragma once
#include <stddef.h>
typedef int OSReturn;
class OSMetaClass {
public:
    static const OSMetaClass *getMetaClassWithName(const void *n) { (void)n; return nullptr; }
    static void *preModLoad(const char *n) { (void)n; return nullptr; }
    static OSReturn postModLoad(void *h) { (void)h; return 0; }
    size_t getClassSize() const { return 0; }
    void *allocClass() const { return nullptr; }
    void instanceConstructed() const {}
};
