#pragma once
#include <IOKit/IOMemoryDescriptor.h>
class IODeviceMemory : public IOMemoryDescriptor {
public:
    static IODeviceMemory *withRange(uint64_t start, uint64_t length);
};
