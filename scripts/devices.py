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
            dev = bd_table[i]
            if dev.type.code == gdb.TYPE_CODE_PTR:
                if int(dev) == 0:
                    continue
                dev = dev.dereference()
            name = dev["name"].string()
            if not name:
                continue
            blk_size = int(dev["block_size"])
            blk_cnt  = int(dev["block_count"])
            max_io   = int(dev["max_io_blks"])
            ctx      = int(dev["ctx"])
            read_fn  = int(dev["read"])
            write_fn = int(dev["write"])
            gdb.write(
                    f"[{i}] name={name:<15} block_size={blk_size}\n"
                    f"blocks={blk_cnt} max_io={max_io} ctx={ctx:#x}\n"
                    f"read= {read_fn:#x} write={write_fn:#x}\n"
                    )
ShowBlockDevices(16)
