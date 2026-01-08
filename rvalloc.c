#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#define VALIDITY_HEX 0xDEADBEEF
#define PAGE_SIZE 4096

// TODO: Thoroughly test the program
// TODO: Create the realloc function
// TODO: Make it thread-safe
// TODO: Reduce heap size when page sizes worth of memory is left unused
// TODO: Holy shit, please makes this more readable

struct block_meta{
    size_t size;
    struct block_meta *next;
    struct block_meta *prev;
    int free;
    int valid;
}__attribute__((aligned(16)));

struct heap_meta{
    size_t size;
    size_t free;
    int blocks;
    struct block_meta *head;
    struct block_meta *tail;
};

struct heap_meta heap = { .size = 0, .free = 0, .blocks = 0, .head = NULL, .tail = NULL };

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// Logic of the heap is basically, it creates a big chunk, then divides the chunk to satisfy each request
// if a request can't be satisfied, then we expand the heap from the tail and allocate what the request needs and keep the rest

void heap_init(void){
    heap.head = mmap(NULL, PAGE_SIZE, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, 0, 0);
    if (heap.head == MAP_FAILED) return;
    heap.head->free = 1;
    heap.head->size = PAGE_SIZE - sizeof(struct block_meta);
    heap.head->next = NULL;
    heap.head->valid = VALIDITY_HEX;
    heap.head->prev = NULL;
    heap.size = PAGE_SIZE;
    heap.free = heap.size - sizeof(struct block_meta);
    heap.blocks = 1;
    heap.tail = heap.head;
}

void *rvalloc(size_t size){
    if (size <= 0) return NULL;

    pthread_mutex_lock(&lock);

    if (heap.size == 0) heap_init();

    if (heap.head == MAP_FAILED) {
        pthread_mutex_unlock(&lock);
        return NULL;
    }

    size = (size + 15) & ~15; // for alignment

    struct block_meta *iterator = heap.head;
    if (heap.free >= size + sizeof(struct block_meta)) {
        while (iterator) {
            if (iterator->free && iterator->size >= size){
                if (iterator->size - size >= sizeof(struct block_meta) + 16) {
                    struct block_meta *temp = iterator->next;
                    struct block_meta *new_block = (struct block_meta*)((uint8_t*)iterator + sizeof(struct block_meta) + size);

                    new_block->size = iterator->size - sizeof(struct block_meta) - size;
                    new_block->free = 1;
                    new_block->next = temp;
                    new_block->prev = iterator;
                    new_block->valid = VALIDITY_HEX;

                    heap.blocks += 1;
                    if (temp) temp->prev = new_block;
                    if (iterator == heap.tail) heap.tail = new_block;

                    iterator->size = size;
                    iterator->next = new_block;

                    heap.free -= size + sizeof(struct block_meta);
                } else {
                    heap.free -= iterator->size;
                }

                iterator->free = 0;

                pthread_mutex_unlock(&lock);
                return (void *)(iterator + 1);
            }
            iterator = iterator->next;
        }
    }

    size_t alloc_size = ((size + (sizeof(struct block_meta) * 2) + 16 + PAGE_SIZE - 1) / PAGE_SIZE) * PAGE_SIZE;
    struct block_meta *mstart = mmap(NULL, alloc_size, PROT_WRITE | PROT_READ, MAP_ANON | MAP_PRIVATE, 0, 0);

    if (mstart == MAP_FAILED) {
        pthread_mutex_unlock(&lock);
        return NULL;
    }

    heap.size += alloc_size;
    mstart->free = 0;
    heap.tail->next = mstart;
    mstart->prev = heap.tail;
    mstart->size = size;
    mstart->next = (struct block_meta*)((uint8_t*)mstart + sizeof(struct block_meta) + size);
    mstart->next->next = NULL;
    mstart->next->prev = mstart;
    mstart->next->free = 1;
    mstart->next->valid = VALIDITY_HEX;
    mstart->next->size = alloc_size - (sizeof(struct block_meta) * 2 + size);
    heap.free += mstart->next->size;
    heap.blocks += 2;
    mstart->valid = VALIDITY_HEX;
    heap.tail = mstart->next;
    pthread_mutex_unlock(&lock);
    return (void *)(mstart + 1);
}

void rvfree(void *given){
    if (!given) return;
    struct block_meta* p = (struct block_meta*)((uint8_t*)given - sizeof(struct block_meta));
    if (p->valid != VALIDITY_HEX) return;

    pthread_mutex_lock(&lock);
    if (p->free) {
        pthread_mutex_unlock(&lock);
        return;
    }

    heap.free += p->size;

    if (p != heap.head && p->prev->free && (uint8_t*)p->prev + sizeof(struct block_meta) + p->prev->size == (uint8_t*)p) {
        p->prev->size += p->size + sizeof(struct block_meta);
        p->prev->next = p->next;
        heap.blocks--;
        heap.free += sizeof(struct block_meta);
        if (p == heap.tail) {
            heap.tail = p->prev;
        } else {
            p->next->prev = p->prev;
        }
        p = p->prev;
    }

    if (p != heap.tail && p->next->free && (uint8_t*)p + sizeof(struct block_meta) + p->size == (uint8_t*)p->next) {
        p->size += p->next->size + sizeof(struct block_meta);
        heap.free += sizeof(struct block_meta);
        heap.blocks--;
        if (p->next == heap.tail) {
            heap.tail = p;
        } else {
            p->next->next->prev = p;
        }
        p->next = p->next->next;
    }

    p->free = 1;
    pthread_mutex_unlock(&lock);
    return;
}

void *revalloc(void *old_ptr, size_t size){
    if (!old_ptr) {
        return rvalloc(size);
    }

    if (size == 0) {
        rvfree(old_ptr);
        return NULL;
    }

    struct block_meta *meta = (struct block_meta*)((uint8_t*)old_ptr - sizeof(struct block_meta));
    size_t old_size = meta->size;

    size_t new_size = size < old_size ? size : old_size;

    void *new_ptr = rvalloc(size);
    if (!new_ptr) {
        rvfree(old_ptr);
        return NULL;
    }

    memcpy(new_ptr, old_ptr, new_size);
    rvfree(old_ptr);

    return new_ptr;
}
