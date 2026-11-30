#pragma once
#include <IOKit/IOTypes.h>
class IOService {
public:
    virtual ~IOService() {}
    virtual bool init() { return true; }
    virtual void release() {}
    virtual bool setProperty(const char *k, const void *v) { (void)k; (void)v; return true; }
    virtual bool setProperty(const char *k, uint64_t v, unsigned bits) { (void)k; (void)v; (void)bits; return true; }
    virtual bool attach(IOService *p) { (void)p; return true; }
    virtual void registerService() {}
    static IOService *getPlatform() { return nullptr; }
};
#define kOSBooleanTrue ((const void *)1)
