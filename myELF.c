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
    if (num_open_files == 0) {
        printf("No ELF files are currently mapped.\n");
        return;
    }
    
    for (int i = 0; i < num_open_files; i++) {
        Elf32_Ehdr *ehdr = (Elf32_Ehdr *) elf_files[i].map_start;
        Elf32_Shdr *shdr = (Elf32_Shdr *) ((char *)elf_files[i].map_start + ehdr->e_shoff);
        Elf32_Shdr *sh_strtab = &shdr[ehdr->e_shstrndx];
        const char *sh_strtab_p = (const char *)elf_files[i].map_start + sh_strtab->sh_offset;
        
        printf("File %s\n", elf_files[i].file_name);
        if (debug_mode) {
            fprintf(stderr, "Debug: shstrndx=%d, sh_strtab_offset=%#x\n", 
                    ehdr->e_shstrndx, sh_strtab->sh_offset);
        }
        
        printf("[Nr] Name              Addr     Off    Size   Type\n");
        for (int j = 0; j < ehdr->e_shnum; j++) {
            const char *name = sh_strtab_p + shdr[j].sh_name;
            printf("[%2d] %-17s %08x %06x %06x %x\n", 
                   j, name, shdr[j].sh_addr, shdr[j].sh_offset, shdr[j].sh_size, shdr[j].sh_type);
        }
        printf("\n");
    }
}

void print_symbols() {
    if (num_open_files == 0) {
        printf("No ELF files are currently mapped.\n");
        return;
    }
    
    for (int i = 0; i < num_open_files; i++) {
        Elf32_Ehdr *ehdr = (Elf32_Ehdr *) elf_files[i].map_start;
        Elf32_Shdr *shdr = (Elf32_Shdr *) ((char *)elf_files[i].map_start + ehdr->e_shoff);
        Elf32_Shdr *sh_strtab = &shdr[ehdr->e_shstrndx];
        const char *sh_strtab_p = (const char *)elf_files[i].map_start + sh_strtab->sh_offset;
        
        for (int j = 0; j < ehdr->e_shnum; j++) {
            if (shdr[j].sh_type == SHT_SYMTAB || shdr[j].sh_type == SHT_DYNSYM) {
                Elf32_Sym *symtab = (Elf32_Sym *)((char *)elf_files[i].map_start + shdr[j].sh_offset);
                int num_syms = shdr[j].sh_size / sizeof(Elf32_Sym);
                Elf32_Shdr *strtab_sec = &shdr[shdr[j].sh_link];
                const char *strtab_p = (const char *)elf_files[i].map_start + strtab_sec->sh_offset;
                
                printf("File %s\n", elf_files[i].file_name);
                if (debug_mode) {
                    fprintf(stderr, "Debug: Symbol table '%s' size %#x, %d entries\n", 
                            sh_strtab_p + shdr[j].sh_name, shdr[j].sh_size, num_syms);
                }
                
                printf("[Nr] Value    Sec_idx Sec_name         Sym_name\n");
                for (int k = 0; k < num_syms; k++) {
                    const char *sym_name = strtab_p + symtab[k].st_name;
                    char sec_name[32] = "";
                    
                    if (symtab[k].st_shndx == SHN_UNDEF) {
                        strcpy(sec_name, "UNDEF");
                    } else if (symtab[k].st_shndx == SHN_ABS) {
                        strcpy(sec_name, "ABS");
                    } else if (symtab[k].st_shndx == SHN_COMMON) {
                        strcpy(sec_name, "COMMON");
                    } else if (symtab[k].st_shndx < ehdr->e_shnum) {
                        strncpy(sec_name, sh_strtab_p + shdr[symtab[k].st_shndx].sh_name, 31);
                    } else {
                        strcpy(sec_name, "UNKNOWN");
                    }
                    
                    printf("[%2d] %08x %7d %-16s %s\n", 
                           k, symtab[k].st_value, symtab[k].st_shndx, sec_name, sym_name);
                }
                printf("\n");
            }
        }
    }
}

void print_relocations() {
    if (num_open_files == 0) {
        printf("No ELF files are currently mapped.\n");
        return;
    }
    
    for (int i = 0; i < num_open_files; i++) {
        Elf32_Ehdr *ehdr = (Elf32_Ehdr *) elf_files[i].map_start;
        Elf32_Shdr *shdr = (Elf32_Shdr *) ((char *)elf_files[i].map_start + ehdr->e_shoff);
        
        int printed_file = 0;
        
        for (int j = 0; j < ehdr->e_shnum; j++) {
            if (shdr[j].sh_type == SHT_REL) {
                if (!printed_file) {
                    printf("File %s\n", elf_files[i].file_name);
                    printed_file = 1;
                }
                
                Elf32_Rel *rel = (Elf32_Rel *)((char *)elf_files[i].map_start + shdr[j].sh_offset);
                int num_rels = shdr[j].sh_size / sizeof(Elf32_Rel);
                
                Elf32_Shdr *symtab_sec = &shdr[shdr[j].sh_link];
                Elf32_Sym *symtab = (Elf32_Sym *)((char *)elf_files[i].map_start + symtab_sec->sh_offset);
                
                Elf32_Shdr *strtab_sec = &shdr[symtab_sec->sh_link];
                const char *strtab_p = (const char *)elf_files[i].map_start + strtab_sec->sh_offset;
                
                Elf32_Shdr *sh_strtab = &shdr[ehdr->e_shstrndx];
                const char *sh_strtab_p = (const char *)elf_files[i].map_start + sh_strtab->sh_offset;
                
                printf("Relocation section '%s' at offset %#x contains %d entries:\n",
                       sh_strtab_p + shdr[j].sh_name, shdr[j].sh_offset, num_rels);
                       
                printf("Offset   Info     Type     Sym.Value Sym.Name\n");
                for (int k = 0; k < num_rels; k++) {
                    int sym_idx = ELF32_R_SYM(rel[k].r_info);
                    int type = ELF32_R_TYPE(rel[k].r_info);
                    
                    int sym_value = symtab[sym_idx].st_value;
                    const char *sym_name = strtab_p + symtab[sym_idx].st_name;
                    
                    printf("%08x %08x %-8d %08x  %s\n", 
                           rel[k].r_offset, rel[k].r_info, type, sym_value, sym_name);
                }
                printf("\n");
            }
        }
    }
}

Elf32_Sym* get_symtab(int file_idx, int *out_num_syms, const char **out_strtab) {
    Elf32_Ehdr *ehdr = (Elf32_Ehdr *) elf_files[file_idx].map_start;
    Elf32_Shdr *shdr = (Elf32_Shdr *) ((char *)elf_files[file_idx].map_start + ehdr->e_shoff);
    for (int j = 0; j < ehdr->e_shnum; j++) {
        if (shdr[j].sh_type == SHT_SYMTAB) {
            *out_num_syms = shdr[j].sh_size / sizeof(Elf32_Sym);
            Elf32_Shdr *strtab_sec = &shdr[shdr[j].sh_link];
            *out_strtab = (const char *)elf_files[file_idx].map_start + strtab_sec->sh_offset;
            return (Elf32_Sym *)((char *)elf_files[file_idx].map_start + shdr[j].sh_offset);
        }
    }
    return NULL;
}

void check_files_for_merge() {
    if (num_open_files < 2) {
        printf("Error: need 2 mapped ELF files for merge check.\n");
        return;
    }
    
    int num_syms1 = 0;
    const char *strtab1 = NULL;
    Elf32_Sym *symtab1 = get_symtab(0, &num_syms1, &strtab1);
    
    int num_syms2 = 0;
    const char *strtab2 = NULL;
    Elf32_Sym *symtab2 = get_symtab(1, &num_syms2, &strtab2);
    
    if (!symtab1 || !symtab2) {
        printf("Error: Both files must have a symbol table.\n");
        return;
    }
    
    // Check symbols in F1 against F2
    for (int i = 1; i < num_syms1; i++) {
        const char *name1 = strtab1 + symtab1[i].st_name;
        if (strlen(name1) == 0) continue; // skip unnamed symbols
        
        Elf32_Sym *match = NULL;
        for (int j = 1; j < num_syms2; j++) {
            const char *name2 = strtab2 + symtab2[j].st_name;
            if (strcmp(name1, name2) == 0) {
                match = &symtab2[j];
                break;
            }
        }
        
        int defined1 = (symtab1[i].st_shndx != SHN_UNDEF);
        int defined2 = (match != NULL && match->st_shndx != SHN_UNDEF);
        
        if (defined1 && defined2) {
            printf("Symbol %s multiply defined\n", name1);
        } else if (!defined1 && !defined2) {
            printf("Symbol %s undefined\n", name1);
        }
    }
    
    // Check symbols in F2 that are not in F1 (for undefined only)
    for (int j = 1; j < num_syms2; j++) {
        const char *name2 = strtab2 + symtab2[j].st_name;
        if (strlen(name2) == 0) continue;
        
        if (symtab2[j].st_shndx == SHN_UNDEF) {
            Elf32_Sym *match = NULL;
            for (int i = 1; i < num_syms1; i++) {
                const char *name1 = strtab1 + symtab1[i].st_name;
                if (strcmp(name1, name2) == 0) {
                    match = &symtab1[i];
                    break;
                }
            }
            if (match == NULL) {
                printf("Symbol %s undefined\n", name2);
            }
        }
    }
}

void merge_elf_files() {
    if (num_open_files < 2) {
        printf("Error: need 2 mapped ELF files to merge.\n");
        return;
    }

    int fd_out = open("out.ro", O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd_out < 0) {
        perror("open out.ro");
        return;
    }

    Elf32_Ehdr *ehdr1 = (Elf32_Ehdr *) elf_files[0].map_start;
    Elf32_Ehdr *ehdr2 = (Elf32_Ehdr *) elf_files[1].map_start;

    Elf32_Ehdr out_ehdr = *ehdr1;
    if (write(fd_out, &out_ehdr, sizeof(Elf32_Ehdr)) != sizeof(Elf32_Ehdr)) {
        perror("write ehdr");
        close(fd_out);
        return;
    }

    int shnum = ehdr1->e_shnum;
    Elf32_Shdr *out_shdr = malloc(shnum * sizeof(Elf32_Shdr));
    if (!out_shdr) {
        perror("malloc");
        close(fd_out);
        return;
    }
    
    Elf32_Shdr *shdr1 = (Elf32_Shdr *)((char *)elf_files[0].map_start + ehdr1->e_shoff);
    Elf32_Shdr *shdr2 = (Elf32_Shdr *)((char *)elf_files[1].map_start + ehdr2->e_shoff);
    Elf32_Shdr *sh_strtab1 = &shdr1[ehdr1->e_shstrndx];
    const char *sh_strtab1_p = (const char *)elf_files[0].map_start + sh_strtab1->sh_offset;

    Elf32_Shdr *sh_strtab2 = &shdr2[ehdr2->e_shstrndx];
    const char *sh_strtab2_p = (const char *)elf_files[1].map_start + sh_strtab2->sh_offset;

    for (int i = 0; i < shnum; i++) {
        out_shdr[i] = shdr1[i]; 
        const char *name = sh_strtab1_p + shdr1[i].sh_name;
        
        Elf32_Shdr *match2 = NULL;
        for (int j = 0; j < ehdr2->e_shnum; j++) {
            const char *name2 = sh_strtab2_p + shdr2[j].sh_name;
            if (strcmp(name, name2) == 0) {
                match2 = &shdr2[j];
                break;
            }
        }

        if (strcmp(name, ".text") == 0 || strcmp(name, ".data") == 0 || strcmp(name, ".rodata") == 0) {
            out_shdr[i].sh_offset = lseek(fd_out, 0, SEEK_CUR);
            
            if (shdr1[i].sh_size > 0) {
                write(fd_out, (char *)elf_files[0].map_start + shdr1[i].sh_offset, shdr1[i].sh_size);
            }
            
            if (match2 && match2->sh_size > 0) {
                write(fd_out, (char *)elf_files[1].map_start + match2->sh_offset, match2->sh_size);
                out_shdr[i].sh_size = shdr1[i].sh_size + match2->sh_size;
            }
        } else if (shdr1[i].sh_type == SHT_SYMTAB) {
            out_shdr[i].sh_offset = lseek(fd_out, 0, SEEK_CUR);
            
            Elf32_Sym *symtab = malloc(shdr1[i].sh_size);
            memcpy(symtab, (char *)elf_files[0].map_start + shdr1[i].sh_offset, shdr1[i].sh_size);
            
            int num_syms = shdr1[i].sh_size / sizeof(Elf32_Sym);
            
            int num_syms2 = 0;
            const char *strtab2 = NULL;
            Elf32_Sym *symtab2 = get_symtab(1, &num_syms2, &strtab2);
            
            Elf32_Shdr *strtab_sec = &shdr1[shdr1[i].sh_link];
            const char *strtab1_p = (const char *)elf_files[0].map_start + strtab_sec->sh_offset;

            for (int k = 1; k < num_syms; k++) {
                if (symtab[k].st_shndx == SHN_UNDEF) {
                    const char *name1 = strtab1_p + symtab[k].st_name;
                    
                    if (symtab2) {
                        for (int m = 1; m < num_syms2; m++) {
                            const char *name2 = strtab2 + symtab2[m].st_name;
                            if (strcmp(name1, name2) == 0 && symtab2[m].st_shndx != SHN_UNDEF) {
                                symtab[k].st_shndx = symtab2[m].st_shndx;
                                Elf32_Shdr *defining_sec_f1 = &shdr1[symtab2[m].st_shndx];
                                symtab[k].st_value = symtab2[m].st_value + defining_sec_f1->sh_size;
                                break;
                            }
                        }
                    }
                }
            }
            if (shdr1[i].sh_size > 0) {
                write(fd_out, symtab, shdr1[i].sh_size);
            }
            free(symtab);
        } else if (shdr1[i].sh_type != SHT_NULL && shdr1[i].sh_type != SHT_NOBITS) {
            out_shdr[i].sh_offset = lseek(fd_out, 0, SEEK_CUR);
            if (shdr1[i].sh_size > 0) {
                write(fd_out, (char *)elf_files[0].map_start + shdr1[i].sh_offset, shdr1[i].sh_size);
            }
        } else if (shdr1[i].sh_type == SHT_NOBITS && match2) {
            if (strcmp(name, ".bss") == 0) {
                out_shdr[i].sh_size = shdr1[i].sh_size + match2->sh_size;
            }
        }
    }

    off_t shoff_new = lseek(fd_out, 0, SEEK_CUR);
    write(fd_out, out_shdr, shnum * sizeof(Elf32_Shdr));

    out_ehdr.e_shoff = shoff_new;
    lseek(fd_out, 0, SEEK_SET);
    write(fd_out, &out_ehdr, sizeof(Elf32_Ehdr));

    free(out_shdr);
    close(fd_out);
    printf("Successfully merged files into 'out.ro'\n");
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
        {"Examine ELF <F>ile", 'F', examine_elf_file},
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