#include "../src/common/locate.hpp"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
int main(int, char **v)
{
    int fd = open(v[1], O_RDONLY);
    struct stat st;
    fstat(fd, &st);
    auto p = (const uint8_t *)mmap(0, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    bp::Offsets o, q;
    bp::Locator l(p, st.st_size);
    if (!l.run(o))
        return printf("ECHEC : %s\n", l.error().c_str()), 1;
    std::string t = bp::to_text(o);
    if (!bp::from_text(t, q) || bp::to_text(q) != t || bp::from_text(t.substr(0, 900), q))
        return puts("ECHEC : lecture du fichier d'adresses"), 1;
    FILE *f = fopen(v[2], "w");
    fputs(t.c_str(), f);
    fclose(f);
}
