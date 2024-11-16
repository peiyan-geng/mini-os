#define MEM_SIZE 1000
#define LINEMEM_SIZE FRAMESIZE
#define VARMEM_SIZE VARMEMSIZE
#define BACKING_STORE_DIR "backing_store"
#include "pcb.h"
#include "queue.h"

void assert_linememory_is_empty(void);
size_t allocate_line(const char *line);
void free_line(size_t index);
const char *get_line(size_t index);
void reset_linememory_allocator(void);

void mem_init();
char *mem_get_value(char *var);
void mem_set_value(char *var, char *value);

size_t find_free_page_frame();
size_t select_victim_frame();
void update_page_tables_for_eviction(size_t victim_frame, struct queue *queue);

size_t allocate_page(const char *line[], int num);
int load_page(struct PCB *pcb, int page_number);
int handle_page_fault(struct PCB *pcb, int page_number);