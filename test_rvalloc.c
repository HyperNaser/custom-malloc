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

    printf("Inspecting Heap Metadata\n");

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

bool test_realloc_null() {
    size_t size = 128;
    void *ptr = revalloc(NULL, size);
    if (!ptr) return false;

    struct block_meta *meta = (struct block_meta*)((uint8_t*)ptr - sizeof(struct block_meta));
    bool result = meta->size >= size && !meta->free;

    rvfree(ptr);
    return result && test_heap_meta();
}

bool test_realloc_zero(void) {
    size_t size = 64;
    void *ptr = rvalloc(size);
    if (!ptr) return false;

    void *new_ptr = revalloc(ptr, 0);
    return new_ptr == NULL && test_heap_meta();
}

bool test_realloc_shrink(void) {
    size_t original_size = 256;
    size_t shrink_size = 64;
    void *ptr = rvalloc(original_size);
    if (!ptr) return false;
    memset(ptr, 0xAA, original_size);

    void *new_ptr = revalloc(ptr, shrink_size);
    if (!new_ptr) return false;

    struct block_meta *meta = (struct block_meta*)((uint8_t*)new_ptr - sizeof(struct block_meta));
    bool result = meta->size >= shrink_size;

    rvfree(new_ptr);
    return result && test_heap_meta();
}

bool test_realloc_expand(void) {
    size_t small_size = 32;
    size_t expand_size = 192;

    void *ptr1 = rvalloc(small_size);
    if (!ptr1) return false;

    memset(ptr1, 0xBB, small_size);

    void *new_ptr = revalloc(ptr1, expand_size);
    if (!new_ptr) return false;

    struct block_meta *meta = (struct block_meta*)((uint8_t*)new_ptr - sizeof(struct block_meta));
    bool result = meta->size >= expand_size;

    if (*((uint8_t*)new_ptr) != 0xBB) result = false;

    rvfree(new_ptr);
    return result && test_heap_meta();
}

bool test_realloc_expand_big(void) {
    size_t original_size = 128;
    size_t expand_size = 5000;

    void *ptr1 = rvalloc(original_size);
    if (!ptr1) return false;
    memset(ptr1, 0xCC, original_size);

    void *new_ptr = revalloc(ptr1, expand_size);
    if (!new_ptr) return false;

    struct block_meta *meta = (struct block_meta*)((uint8_t*)new_ptr - sizeof(struct block_meta));
    bool correct_size = meta->size >= expand_size;

    bool data_intact = (*((uint8_t*)new_ptr) == 0xCC) && 
                       (*((uint8_t*)new_ptr + original_size - 1) == 0xCC);

    rvfree(new_ptr);
    return correct_size && data_intact && test_heap_meta();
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

    printf("Test heap meta (Initial): \t%s\n\n", run_test(test_heap_meta()));

    printf("Test linked list (Create): \t%s\n\n", run_test(test_create_linked_list(head, size)));

    printf("Test linked list (Free): \t%s\n\n", run_test(test_free_linked_list(head, size)));

    printf("Test huge node: \t%s\n\n", run_test(test_huge_node(size * 300)));

    head_init(&head);
    printf("Test huge list (Create): \t%s\n\n", run_test(test_create_linked_list(head, size * 300)));

    printf("Test huge list (Free): \t%s\n\n", run_test(test_free_linked_list(head, size * 300)));

    printf("Test realloc (NULL): \t%s\n\n", run_test(test_realloc_null()));

    printf("Test realloc (Zero): \t%s\n\n", run_test(test_realloc_zero()));

    printf("Test realloc (Shrink): \t%s\n\n", run_test(test_realloc_shrink()));

    printf("Test realloc (Expand): \t%s\n\n", run_test(test_realloc_expand()));

    printf("Test realloc (Expand Big): \t%s\n\n", run_test(test_realloc_expand_big()));

    printf("Test multithreading: \t%s\n\n", run_test(test_multithreading(30)));

    return 0;
}
