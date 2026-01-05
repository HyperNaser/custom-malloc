#include <assert.h>
#include "./rvalloc.c"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>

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
        if (!newNode) return false;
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

    return test_heap_meta();
}

bool test_free_linked_list(struct node *head, int n){
    struct node *current = head;
    for (int i = 0; i < n; i++) {
        if (current == NULL) return false;
        if (current->next) current->next->prev = current->prev;
        struct node *temp = current->next;
        rvfree(current);
        current = temp;
    }
    return test_heap_meta();
}

bool test_huge_node(int n) {
    size_t mega_size = n * sizeof(struct node);
    void *ptr = rvalloc(mega_size);

    if (ptr) {
        memset(ptr, 0xEE, mega_size);
        rvfree(ptr);
    }

    return test_heap_meta();
}

void *thread_worker(void *arg) {
    for (int i = 0; i < 1000; i++) {
        size_t size = (rand() % 128) + 16;
        int *ptr = rvalloc(size);
        if (!ptr) continue;

        *ptr = 0xDEADBEEF;
        if (*ptr != 0xDEADBEEF) {
            printf("Memory corruption detected inside thread\n");
            exit(1);
        }
        rvfree(ptr);
    }

    return NULL;
}

bool test_multithreading(int n) {
    pthread_t threads[n];
    for (int i = 0; i < n; i++) {
        pthread_create(&threads[i], NULL, thread_worker, NULL);
    }
    for (int i = 0; i < n; i++) {
        pthread_join(threads[i], NULL);
    }
    return test_heap_meta();
}

char *run_test(bool v){
    return v ? "Passed" : "Failed";
}

void head_init(struct node **head){
    *head = rvalloc(sizeof(struct node));
    (*head)->next = NULL;
    (*head)->prev = NULL;
    (*head)->value = 0;
}

int main(void){
    printf("Size of node: %ld\n", sizeof(struct node));
    printf("Size of meta: %ld\n", sizeof(struct block_meta));

    puts("Starting tests...");
    struct node *head;
    head_init(&head);
    int size = 10;

    printf("Test heap meta (Initial): \t%s\n", run_test(test_heap_meta()));

    printf("Test linked list (Create): \t%s\n", run_test(test_create_linked_list(head, size)));

    printf("Test linked list (Free): \t%s\n", run_test(test_free_linked_list(head, size)));

    printf("Test huge node: \t%s\n", run_test(test_huge_node(size * 300)));

    head_init(&head);
    printf("Test huge list (Create): \t%s\n", run_test(test_create_linked_list(head, size * 300)));

    printf("Test huge list (Free): \t%s\n", run_test(test_free_linked_list(head, size * 300)));

    printf("Test multithreading: \t%s\n", run_test(test_multithreading(30)));

    return 0;
}
