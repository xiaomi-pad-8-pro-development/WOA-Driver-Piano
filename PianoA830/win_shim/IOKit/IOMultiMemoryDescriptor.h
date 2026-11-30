#pragma once
#include <IOKit/IOMemoryDescriptor.h>
class IOMultiMemoryDescriptor : public IOMemoryDescriptor {
public:
    static IOMultiMemoryDescriptor *withDescriptors(IOMemoryDescriptor **descriptors, uint32_t withCount, IODirection withDirection, bool asReference = false);
    static IOMultiMemoryDescriptor *withBuffers(IOBufferMemoryDescriptor **descriptors, uint32_t count) {
        return withDescriptors((IOMemoryDescriptor **)descriptors, count, kIODirectionInOut, false);
    }
};
