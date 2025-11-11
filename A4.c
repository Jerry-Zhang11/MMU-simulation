#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>      
#include <sys/mman.h>   
#include <unistd.h>     
#include <string.h>     

#define BUFFER_SIZE 10
#define OFFSET_BITS 8
#define TOTAL_FRAME 128
#define TLB_SIZE 16

typedef struct{
    int page_number;
    int frame_number;
} TLBentry;

TLBentry TLB[TLB_SIZE];
int cur_TLBindex = 0;
int TLB_num = 0;

// Function declarations
int search_TLB(int page_number);
void TLB_Add(int page_number, int frame_number);
void TLB_Update(int prev_page_number, int cur_page_number, int cur_frame_number);

int main(){
    FILE *fptr = fopen("address.txt", "r"); 
    if (fptr == NULL) {
        perror("Error opening addresses.txt");
        return 1;
    }

    // Initialize page table
    int page_table[256];
    for(int i = 0; i < 256; i++){
        page_table[i] = -1;
    }
    
    // Initialize TLB
    for(int i = 0; i < TLB_SIZE; i++){
        TLB[i].page_number = -1;
        TLB[i].frame_number = -1;
    }
    
    signed char physical_memory[TOTAL_FRAME * 256];
    int frame_used = 0;
    int cur_frame = 0;
    int page_fault_num = 0;
    int tlb_hit_num = 0;

    int backing_store_fd = open("BACKING_STORE.bin", O_RDONLY);
    if (backing_store_fd == -1) {
        perror("Error opening BACKING_STORE.bin");
        fclose(fptr);
        return 1;
    }
    
    signed char* backing_store = mmap(NULL, 65536, PROT_READ, MAP_PRIVATE, backing_store_fd, 0);                      
    if (backing_store == MAP_FAILED) {
        perror("Error mapping BACKING_STORE.bin");
        close(backing_store_fd);
        fclose(fptr);
        return 1;
    }

    char buff[BUFFER_SIZE];
    while(fgets(buff, BUFFER_SIZE, fptr) != NULL){
        int logical_address = atoi(buff);

        int page_number = logical_address >> OFFSET_BITS;
        int offset_mask = (1 << OFFSET_BITS) - 1;
        int page_offset = logical_address & offset_mask;

        int frame_number;
        
        // Check TLB first
        frame_number = search_TLB(page_number);
        
        if(frame_number != -1){
            // TLB hit
            tlb_hit_num++;
        }
        else{
            // TLB miss, then check page table
            if(page_table[page_number] == -1){
                // Page fault
                page_fault_num++;
                
                int frame_to_use = cur_frame;  // Save current frame
                
                if(frame_used < TOTAL_FRAME){
                    // Still have empty frames
                    page_table[page_number] = frame_to_use;
                    frame_used++;
                }
                else{
                    // Need to replace a page (FIFO)
                    int prev_page_number = -1;
                    for(int i = 0; i < 256; i++){
                        if(page_table[i] == frame_to_use){
                            page_table[i] = -1;  // FIX: = not ==
                            prev_page_number = i;
                            break;
                        }
                    }

                    page_table[page_number] = frame_to_use;
                    
                    // Update TLB if replaced page was in TLB
                    if(prev_page_number != -1 && search_TLB(prev_page_number) != -1){
                        TLB_Update(prev_page_number, page_number, frame_to_use);
                    }
                    else{
                        TLB_Add(page_number, frame_to_use);
                    }
                }

                // Copy page from backing store to physical memory
                memcpy(&physical_memory[frame_to_use * 256],
                       &backing_store[page_number * 256],
                       256);
                
                // If we didn't add to TLB in replacement, add now
                if(frame_used <= TOTAL_FRAME){
                    TLB_Add(page_number, frame_to_use);
                }
                
                frame_number = frame_to_use;
                cur_frame = (cur_frame + 1) % TOTAL_FRAME;  // Increment after use
            }
            else{
                // Page in memory but not in TLB
                frame_number = page_table[page_number];
                TLB_Add(page_number, frame_number);
            }
        }

        int physical_address = frame_number * 256 + page_offset;
        signed char value = physical_memory[physical_address];

        printf("Virtual address: %d Physical address: %d Value: %d\n", 
               logical_address, physical_address, value);
    }
    
    // Print stats
    printf("\nPage Faults: %d\n", page_fault_num);
    printf("TLB Hits: %d\n", tlb_hit_num);
    
    // Cleanup
    munmap(backing_store, 65536);
    close(backing_store_fd);
    fclose(fptr);

    return 0;
}

int search_TLB(int page_number){
    for(int i = 0; i < TLB_num; i++){  
        if(TLB[i].page_number == page_number){
            return TLB[i].frame_number;
        }
    }
    return -1;
}

void TLB_Add(int page_number, int frame_number){
    TLB[cur_TLBindex].page_number = page_number;
    TLB[cur_TLBindex].frame_number = frame_number;
    
    if(TLB_num < TLB_SIZE){
        TLB_num++;
    }
    
    cur_TLBindex = (cur_TLBindex + 1) % TLB_SIZE;
}

void TLB_Update(int prev_page_number, int cur_page_number, int cur_frame_number){
    for(int i = 0; i < TLB_SIZE; i++){
        if(TLB[i].page_number == prev_page_number){
            TLB[i].page_number = cur_page_number;      
            TLB[i].frame_number = cur_frame_number;
            break;
        }
    }
}