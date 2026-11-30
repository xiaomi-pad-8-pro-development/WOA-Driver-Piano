#pragma once
#include <IOKit/IOTypes.h>
class IOMemoryMap {
public:
    virtual ~IOMemoryMap() {}
    virtual IOVirtualAddress getVirtualAddress() = 0;
    virtual void release() = 0;
};
class IOMemoryDescriptor {
public:
    virtual ~IOMemoryDescriptor() {}
    virtual void retain() = 0;
    virtual void release() = 0;
    virtual IOReturn prepare(IODirection forDirection = kIODirectionNone) = 0;
    virtual IOReturn complete(IODirection forDirection = kIODirectionNone) = 0;
    virtual IOByteCount getLength() const = 0;
    virtual uint64_t getPhysicalSegment(IOByteCount offset, IOByteCount *length, IOOptionBits options = 0) = 0;
    virtual IOMemoryMap *map(IOOptionBits options = 0) { (void)options; return nullptr; }
    virtual IOMemoryMap *createMappingInTask(task_t intoTask, uint64_t atAddress, IOOptionBits options, IOByteCount offset = 0, IOByteCount length = 0) {
        (void)intoTask; (void)atAddress; (void)offset; (void)length;
        return map(options);
    }
    static IOMemoryDescriptor *withAddressRange(uint64_t address, uint64_t length, IOOptionBits options, task_t task);
};
