#pragma once
class OSSymbol {
public:
    static const OSSymbol *withCString(const char *s) { (void)s; return nullptr; }
    void release() const {}
};
