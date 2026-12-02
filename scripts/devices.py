import gdb

"""
reference struct:
struct blockdev {
 char name[16];
 uint32_t block_size;
 uint32_t block_count;
 uint32_t max_io_blks;
 void *ctx;
 int (*read)(struct blockdev *, uint64_t lba, uint32_t n, void *buf);
 int (*write)(struct blockdev*, uint64_t lba, uint32_t n, const void *buf);
};
"""

class ShowBlockDevices(gdb.Command):
    def __init__(self, max_devs):
        self.max_devs = max_devs
        super().__init__("show-devices", gdb.COMMAND_DATA)
    def invoke(self, arg, tty):
        table = gdb.string_to_argv(arg)[0] if arg else []
        if not table:
            print("use show-devices bd_table")
            return
        bd_table = gdb.parse_and_eval(table)
        for i in range(self.max_devs):
            print(f"{bd_table[i]}")
ShowBlockDevices(16)
