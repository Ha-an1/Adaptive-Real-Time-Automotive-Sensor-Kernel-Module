#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

/* 
 * User-space unit test validating the strict priority
 * scheduling logic of the real-time sensor module queue.
 * Earliest Deadline First -> Priority -> Enqueue Time 
 */

enum rt_priority { HIGH = 0, MEDIUM, LOW };

struct packet {
    uint64_t deadline;
    uint32_t priority;
};

struct request {
    struct packet pkt;
    uint64_t enqueue_time;
    struct request *next;
};

struct request *head = NULL;

int compare_requests(struct request *a, struct request *b) {
    if (a->pkt.deadline < b->pkt.deadline) return -1;
    if (a->pkt.deadline > b->pkt.deadline) return 1;

    if (a->pkt.priority < b->pkt.priority) return -1;
    if (a->pkt.priority > b->pkt.priority) return 1;

    if (a->enqueue_time < b->enqueue_time) return -1;
    if (a->enqueue_time > b->enqueue_time) return 1;

    return 0;
}

void enqueue(uint64_t deadline, uint32_t priority, uint64_t enqueue_time) {
    struct request *req = malloc(sizeof(struct request));
    req->pkt.deadline = deadline;
    req->pkt.priority = priority;
    req->enqueue_time = enqueue_time;
    req->next = NULL;

    if (!head || compare_requests(req, head) < 0) {
        req->next = head;
        head = req;
        return;
    }

    struct request *curr = head;
    while (curr->next && compare_requests(req, curr->next) >= 0) {
        curr = curr->next;
    }
    req->next = curr->next;
    curr->next = req;
}

void print_queue() {
    struct request *curr = head;
    printf("Queue Order:\n");
    while (curr) {
        printf("Deadline: %lu, Priority: %u, Arrival: %lu\n", 
               curr->pkt.deadline, curr->pkt.priority, curr->enqueue_time);
        curr = curr->next;
    }
}

int main() {
    printf("Enqueuing requests out of order...\n");
    
    /* Mix of deadlines, priorities, and arrival times */
    enqueue(50, LOW, 100);    /* Later deadline */
    enqueue(10, HIGH, 105);   /* Earliest deadline */
    enqueue(10, HIGH, 101);   /* Earliest deadline, same prio, earlier arrival -> should be first */
    enqueue(10, MEDIUM, 102); /* Earliest deadline, lower prio */
    
    print_queue();
    
    /* Verify first element */
    if (head->pkt.deadline == 10 && head->pkt.priority == HIGH && head->enqueue_time == 101) {
        printf("\nTEST PASSED: Priority queue sorts correctly.\n");
    } else {
        printf("\nTEST FAILED: Incorrect sorting logic.\n");
    }

    return 0;
}
