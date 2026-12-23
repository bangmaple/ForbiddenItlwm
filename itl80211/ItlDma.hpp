//
//  ItlDma.hpp
//  AirportItlwm
//
//  Created by laobamac on 2026/10/7.
//  Copyright © 2026 laobamac. All rights reserved.
//

#ifndef ItlDma_hpp
#define ItlDma_hpp

#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOMapper.h>
#include <IOKit/IOLocks.h>
#include <IOKit/pci/IOPCIDevice.h>

class ItlDmaArena;

struct ItlDmaBuffer {
    ItlDmaArena *arena;
    void *vaddr;
    uint64_t address;
    uint32_t size;
    uint16_t block;
    uint16_t page;
    uint16_t pages;
};

class ItlDmaArena {
public:
    static ItlDmaArena *create(IOPCIDevice *device, IOService *owner, uint8_t bits);
    bool allocate(uint32_t size, uint32_t alignment, ItlDmaBuffer &buffer);
    void deallocate(ItlDmaBuffer &buffer);
    void retire(ItlDmaBuffer &buffer);
    void deferRecycling();
    void reclaim();
    uint32_t freeBytes();
    void publishStats();
    void destroy();

private:
    enum : uint32_t {
        PageSize = 4096,
        PagesPerBlock = 256,
        BlockSize = PageSize * PagesPerBlock,
        BlockCount = 32,        // default pool: 32 MiB
        MaxBlockCount = 64,     // BZ family (AirportBZ): 8192 RX buffers need 32 MiB alone
        Occupied = 0xffff,
        Retired = 0x8000
    };

    struct Block {
        IOBufferMemoryDescriptor *memory;
        IODMACommand *command;
        void *vaddr;
        uint64_t address;
        uint16_t runs[PagesPerBlock];
        bool prepared;
    };

    bool initialize(IOPCIDevice *device, IOService *owner, uint8_t bits);
    Block blocks[MaxBlockCount];
    uint32_t blockCount;   // blocks in use: BlockCount, or MaxBlockCount on BZ
    IOSimpleLock *lock;
    IOPCIDevice *device;
    IOService *owner;
    IOMapper *mapper;
    uint32_t usedPages;
    uint32_t highWaterPages;
    uint32_t retiredPages;
    uint32_t failures;
    uint32_t publishedUsedPages;
    uint32_t publishedHighWaterPages;
    uint32_t publishedRetiredPages;
    uint32_t publishedFailures;
    bool opened;
    bool recyclingDeferred;
    bool publishedDeferred;
    bool statsPublished;
    bool enforce4GiBBoundary;   // BZ (0x7740/0x272B): no buffer may cross a 4 GiB line
};

#endif
