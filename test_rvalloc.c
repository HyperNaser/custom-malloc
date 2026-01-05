#include <assert.h>
#include "./rvalloc.c"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>

struct node {
    int value;
    struct node *next;
    struct node *prev;
};

bool test_heap_meta(void){
    struct block_meta *current = heap.head;
    size_t calculated_size = 0; 
    size_t calculated_free = 0;
    int blocks = 0;

    printf("\nInspecting Heap Metadata\n");

    while (current) {
        if (current->valid != VALIDITY_HEX) {
            printf("CRITICAL: Heap corruption detected at %p\n", (void*)current);
            return false;
        }

        blocks++;

        calculated_size += current->size + sizeof(struct block_meta);

        if (current->free) {
            calculated_free += current->size;
        }

        current = current->next;
    }

    printf("Calculated: free=%zu blocks=%d size=%zu used=%zu\n", calculated_free, blocks, calculated_size, calculated_size - calculated_free);
    printf("Expected:   free=%zu blocks=%d size=%zu used=%zu\n", heap.free, heap.blocks, heap.size, heap.size - heap.free);

    if (calculated_size != heap.size) {
        printf("FAIL: Total heap size mismatch.\n");
        return false;
    }
    if (calculated_free != heap.free) {
        printf("FAIL: Free memory mismatch.\n");
        return false;
    }
    if (blocks != heap.blocks) {
        printf("FAIL: Block count mismatch.\n");
        return false;
    }

    return true;
}

bool test_create_linked_list(struct node *head, int n){
    struct node *current = head;

    for (int i = 1; i < n; i++) {
        struct node *newNode = rvalloc(sizeof(struct node));
        newNode->next = NULL;
        newNode->prev = current;
        newNode->value = i;
        current->next = newNode;
        current = current->next;
    }

    current = head;
    for (int i = 0; i < n; i++) {
        if (current->value != i) return false;
        if (current->next == NULL && i < n - 1) return false;
        current = current->next;

    }

    return true;
}

bool test_free_linked_list(struct node *head, int n){
    struct node *current = head;
    for (int i = 0; i < n; i++) {
        if (current->next) current->next->prev = current->prev;
        struct node *temp = current->next;
        rvfree(current);
        current = temp;
    }
    return true;
}

char *run_test(bool v){
    return v ? "Passed" : "Failed";
}

int main(void){
    printf("Size of node: %ld\n", sizeof(struct node));
    printf("Size of meta: %ld\n", sizeof(struct block_meta));

    puts("Starting tests...");
    struct node *head = rvalloc(sizeof(struct node));
    head->next = NULL;
    head->prev = NULL;
    head->value = 0;
    int size = 10;

    printf("Test heap meta (Initial): \t%s\n", run_test(test_heap_meta()));

    printf("\nTest linked list (Create): \t%s\n", run_test(test_create_linked_list(head, size)));

    printf("Test heap meta (After Alloc): \t%s\n", run_test(test_heap_meta()));

    printf("\nTest linked list (Free): \t%s\n", run_test(test_free_linked_list(head, size)));

    printf("Test heap meta (After Free): \t%s\n", run_test(test_heap_meta()));
}
