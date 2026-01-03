#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>

#define VALIDITY_HEX 0xDEADBEEF
#define PAGE_SIZE 4096

// TODO: Create the free function
// TODO: Thoroughly test the program
// TODO: Create the realloc function
// TODO: Make it thread-safe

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


// Logic of the heap is basically, it creates a big chunk, then divides the chunk to satisfy each request
// if a request can't be satisfied, then we expand the heap from the tail and allocate what the request needs and keep the rest

void heap_init(void){
    heap.head = mmap(NULL, PAGE_SIZE, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, 0, 0);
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

    if (heap.size == 0) heap_init();

    size = (size + 15) & ~15; // for alignment

    struct block_meta *iterator = heap.head;
    if (heap.free >= size + sizeof(struct block_meta)) {
        while (iterator) {
            if (iterator->free && iterator->size >= size){
                if (iterator->size - size >= sizeof(struct block_meta) + 16) {
                    struct block_meta *temp = iterator->next;
                    iterator->next = (struct block_meta*)((uint8_t*)iterator + sizeof(struct block_meta) + size);
                    iterator->next->size = iterator->size - size;
                    iterator->next->free = 1;
                    iterator->next->next = temp;
                    iterator->next->prev = iterator;
                    iterator->next->valid = VALIDITY_HEX;
                    heap.blocks += 1;
                    if (temp) temp->prev = iterator->next;
                    if (iterator == heap.tail) heap.tail = iterator->next;
                }
                iterator->free = 0;
                iterator->size = size;
                heap.free -= size + sizeof(struct block_meta);
                return (void *)(iterator + 1);
            }
            iterator = iterator->next;
        }
    }

    size_t alloc_size = ((size + (sizeof(struct block_meta) * 2) + 16 + PAGE_SIZE - 1) / PAGE_SIZE) * PAGE_SIZE;
    struct block_meta *mstart = mmap(NULL, alloc_size, PROT_WRITE | PROT_READ, MAP_ANON | MAP_PRIVATE, 0, 0);

    heap.size += alloc_size;
    mstart->free = 0;
    heap.tail->next = mstart;
    mstart->prev = heap.tail;
    heap.tail = mstart;
    mstart->size = size;
    mstart->next = (struct block_meta*)((uint8_t*)mstart + sizeof(struct block_meta) + size);
    mstart->next->next = NULL;
    mstart->next->free = 1;
    mstart->next->valid = VALIDITY_HEX;
    mstart->next->size = alloc_size - (sizeof(struct block_meta) * 2 + size);
    mstart->valid = VALIDITY_HEX;
    mstart += 2;
    return (void *)mstart + 1;
}

struct node {
    int value;
    struct node *next;
};


int main(void){
    struct node *head = rvalloc(sizeof(struct node));
    head->next = NULL;
    head->value = 0;
    struct node *current = head;
    printf("Current blocks in heap = %d\n", heap.blocks);
    for (int i = 1; i < 10; i++) {
        struct node *newNode = rvalloc(sizeof(struct node));
        newNode->value = i;
        newNode->next = NULL;
        current->next = newNode;
        current = current->next;
    }
    printf("Current blocks in heap = %d\n", heap.blocks);

    current = head;
    while (current) {
        printf("%d\t", current->value);
        current = current->next;
    }
    putchar('\n');
}
