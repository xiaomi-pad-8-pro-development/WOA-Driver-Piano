#pragma once
#include <IOKit/IOMemoryDescriptor.h>
class IOBufferMemoryDescriptor : public IOMemoryDescriptor {
public:
    virtual void *getBytesNoCopy() = 0;
    virtual void *getBytesNoCopy(IOByteCount start, IOByteCount withLength) = 0;
    static IOBufferMemoryDescriptor *inTaskWithPhysicalMask(task_t inTask, IOOptionBits options, IOByteCount capacity, uint64_t physicalMask);
    static IOBufferMemoryDescriptor *inTaskWithOptions(task_t inTask, IOOptionBits options, IOByteCount capacity, IOByteCount alignment = 1);
};
