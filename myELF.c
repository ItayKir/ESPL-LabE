#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <elf.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

char debug_mode = 0;

struct elf_file_state {
    int fd;
    void *map_start;
    off_t file_size;
    char file_name[128];
};

struct elf_file_state elf_files[2] = {
    {-1, NULL, 0, ""},
    {-1, NULL, 0, ""}
};
int num_open_files = 0;

struct fun_desc {
    char *name;
    char index;
    void (*fun)();
};

void toggle_debug_mode() {
    debug_mode = !debug_mode;
    if (debug_mode) {
        printf("Debug flag now on\n");                 
    } else {
        printf("Debug flag now off\n");                
    }
}

void examine_elf_file() {
    printf("Enter file name: ");
    char input[256];
    if (fgets(input, sizeof(input), stdin) == NULL) return;
    input[strcspn(input, "\n")] = 0;
    
    if (num_open_files >= 2) {
        printf("Error: Already opened 2 ELF files.\n");
        return;
    }
    
    int fd = open(input, O_RDONLY);
    if (fd < 0) {
        perror("open");
        return;
    }
    
    struct stat fd_stat;
    if (fstat(fd, &fd_stat) != 0) {
        perror("fstat");
        close(fd);
        return;
    }
    
    void *map_start = mmap(NULL, fd_stat.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (map_start == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return;
    }
    
    Elf32_Ehdr *header = (Elf32_Ehdr *) map_start;
    if (strncmp((char*)header->e_ident, ELFMAG, SELFMAG) != 0) {
        printf("Error: '%s' is not a valid ELF file.\n", input);
        munmap(map_start, fd_stat.st_size);
        close(fd);
        return;
    }
    
    int idx = num_open_files;
    elf_files[idx].fd = fd;
    elf_files[idx].map_start = map_start;
    elf_files[idx].file_size = fd_stat.st_size;
    strncpy(elf_files[idx].file_name, input, 128);
    num_open_files++;
    
    printf("Magic:\t\t\t%c %c %c\n", header->e_ident[EI_MAG1], header->e_ident[EI_MAG2], header->e_ident[EI_MAG3]);
    printf("Data:\t\t\t");
    switch(header->e_ident[EI_DATA]) {
        case ELFDATA2LSB: printf("2's complement, little endian\n"); break;
        case ELFDATA2MSB: printf("2's complement, big endian\n"); break;
        default: printf("Unknown data format\n"); break;
    }
    printf("Entry point:\t\t%#x\n", header->e_entry);
    printf("Section header off:\t%d\n", header->e_shoff);
    printf("Num of section headers:\t%d\n", header->e_shnum);
    printf("Size of section hdr:\t%d\n", header->e_shentsize);
    printf("Program header off:\t%d\n", header->e_phoff);
    printf("Num of program headers:\t%d\n", header->e_phnum);
    printf("Size of program hdr:\t%d\n", header->e_phentsize);
}

void print_section_names() {
    printf("Not implemented yet\n");
}

void print_symbols() {
    printf("Not implemented yet\n");
}

void print_relocations() {
    printf("Not implemented yet\n");
}

void check_files_for_merge() {
    printf("Not implemented yet\n");
}

void merge_elf_files() {
    printf("Not implemented yet\n");
}

void quit() {
    if (debug_mode) {
        printf("quitting\n");                          
    }
    for (int i = 0; i < num_open_files; i++) {
        if (elf_files[i].map_start != NULL) {
            munmap(elf_files[i].map_start, elf_files[i].file_size);
            close(elf_files[i].fd);
        }
    }
    exit(0);
}

int main(int argc, char **argv) {
    struct fun_desc menu[] = {
        {"Toggle <D>ebug Mode", 'D', toggle_debug_mode},
        {"<E>xamine ELF File", 'E', examine_elf_file},
        {"Print Section <N>ames", 'N', print_section_names},
        {"Print <S>ymbols", 'S', print_symbols},
        {"Print <R>elocations", 'R', print_relocations},
        {"<C>heck Files for Merge", 'C', check_files_for_merge},
        {"<M>erge ELF Files", 'M', merge_elf_files},
        {"<Q>uit", 'Q', quit},
        {NULL, '\0', NULL}
    };

    char input[256];
    
    while (1) {
        if (debug_mode) {
            fprintf(stderr, "\n--- Debug Information ---\n");
            for (int i = 0; i < num_open_files; i++) {
                fprintf(stderr, "File %d: %s (fd: %d, mapped at: %p)\n", 
                        i, elf_files[i].file_name, elf_files[i].fd, elf_files[i].map_start);
            }
            fprintf(stderr, "-------------------------\n\n");
        }

        printf("Choose action:\n");                             
        for (int i = 0; menu[i].name != NULL; i++) {
            printf("%s\n", menu[i].name);                 
        }

        printf("> "); 
        if (fgets(input, sizeof(input), stdin) == NULL) {
            break; 
        }

        char choice;
        if (sscanf(input, " %c", &choice) != 1) {
            continue; 
        }

        choice = toupper((unsigned char)choice);

        int found = 0;
        for (int i = 0; menu[i].name != NULL; i++) {
            if (toupper((unsigned char)menu[i].index) == choice) {
                menu[i].fun();
                found = 1;
                break;
            }
        }

        if (!found) {
            printf("Invalid option.\n");
        }
        printf("\n");
    }

    return 0;
}