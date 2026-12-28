# ./build/book/book.o
# un .o per ogni comando della shell (src/utilities/shell/<nome>/<nome>.c)
SHELL_COMMANDS = ./build/shell/reboot/reboot.o ./build/shell/quit/quit.o ./build/shell/cls/cls.o ./build/shell/ifconfig/ifconfig.o ./build/shell/gpuinfo/gpuinfo.o ./build/shell/audioinfo/audioinfo.o ./build/shell/beep/beep.o ./build/shell/reload_time/reload_time.o ./build/shell/arptable/arptable.o ./build/shell/ping/ping.o

UTILITIES = ./build/stdlib/stdlib.o ./build/string/string.o ./build/shell/command.o $(SHELL_COMMANDS) ./build/video/video.o ./build/video/kprintf.o ./build/atomic/atomic.o ./build/conversion/conversion.o ./build/patricia_tree/patricia_tree.o ./build/dict/dict.o

SETUP = ./build/setup/setup.o

MASTER_IDT = ./build/idt/body_int/master/pit.o ./build/idt/body_int/master/input_keyboard.o
TIME = ./build/drivers/rtc.o ./build/time/tsc/tsc.o ./build/time/timer.o

SYSCALL = ./build/idt/body_int/syscalls/syscall.o ./build/test_int80h.asm.o ./build/idt/body_int/syscalls/write/write.o ./build/idt/body_int/syscalls/reboot/reboot.o
IDT = ./build/idt/idt.asm.o ./build/idt/idt.o $(MASTER_IDT) $(SLAVE_IDT) $(SYSCALL)

HEAP = ./build/memory/kheap_creation.o ./build/memory/heap_creation.o ./build/memory/malloc.o

PAGING = ./build/memory/paging.o ./build/memory/paging.asm.o ./build/memory/kpaging.o

NET_DRIVERS = ./build/drivers/rtl8139.o ./build/drivers/e1000.o
LINK_LAYER = ./build/net/ethernet/ethernet.o ./build/net/ethernet/arp/arp.o
INTERNET_LAYER = ./build/net/internet/internet.o ./build/net/internet/icmp/icmp.o

NET = $(NET_DRIVERS) ./build/net/net.o $(LINK_LAYER) $(INTERNET_LAYER)

GPU_DRIVERS = ./build/drivers/virtio_gpu.o ./build/drivers/bochs_vbe.o
GPU = ./build/video/gpu.o $(GPU_DRIVERS)

MULTIMEDIA_DRIVERS = ./build/drivers/ac97.o
MULTIMEDIA = ./build/audio/audio.o $(MULTIMEDIA_DRIVERS)

PCI = ./build/pci/pci.o $(NET) $(GPU) $(MULTIMEDIA)

DISK = ./build/fs/pparser.o ./build/disk/disk.o ./build/disk/streamer.o ./build/fs/file.o $(FAT16)
FAT16 = ./build/fs/fat/fat16.o

TASK = ./build/gdt/gdt.asm.o ./build/gdt/gdt.o ./build/task/tss.asm.o ./build/task/task.o

FILES = ./build/kernel.asm.o ./build/kernel.o $(TASK) $(HEAP) $(PAGING) $(UTILITIES) $(IDT) $(DISK) $(SETUP) $(PCI) $(TIME) ./build/io/io.asm.o ./build/enigma/enigma.o
$(shell mkdir -p ./bin ./tmp/os_iso $(sort $(dir $(FILES))))

INCLUDES = -I./src
FLAGS = -g -ffreestanding -falign-jumps -falign-functions -falign-labels -falign-loops -fstrength-reduce -fomit-frame-pointer -finline-functions -Wno-unused-function -fno-builtin -Werror -Wno-unused-label -Wno-cpp -Wno-unused-parameter -nostdlib -nostartfiles -nodefaultlibs -Wall -O0 -Iinc


all: ./bin/boot.bin ./bin/kernel.bin
	rm -rf ./bin/os.bin
	dd if=./bin/boot.bin >> ./bin/os.bin
	dd if=./bin/kernel.bin >> ./bin/os.bin
	dd if=/dev/zero bs=1048576 count=16 >> ./bin/os.bin
	sudo mkdir -p /mnt/d
	sudo mount -t vfat ./bin/os.bin /mnt/d
	# Copy a file over
	sudo cp ./config.con /mnt/d
	# ip delle schede di rete, letto all'avvio da init_scheda_rete()
	sudo cp ./net.con /mnt/d
	sudo umount /mnt/d
./bin/kernel.bin: $(FILES)
	i686-elf-ld -g -relocatable $(FILES) -o ./build/kernelfull.o
	i686-elf-gcc $(FLAGS) -T ./src/linker.ld -o ./bin/kernel.bin -ffreestanding -O0 -nostdlib ./build/kernelfull.o -lgcc
	# il boot carica 200 settori (boot.asm): un kernel piu' grande arriverebbe monco in ram
	@test $$(stat -c %s ./bin/kernel.bin) -le 102400 || { echo "kernel.bin supera i 200 settori letti dal boot"; rm -f ./bin/kernel.bin; exit 1; }


iso: ./bin/os.bin
	mkdir -p ./iso/boot/grub
	cp ./bin/os.bin ./iso/boot/os.bin
	echo 'menuentry "My OS" {' > ./iso/boot/grub/grub.cfg
	echo '  multiboot /boot/os.bin' >> ./iso/boot/grub/grub.cfg
	echo '  boot' >> ./iso/boot/grub/grub.cfg
	echo '}' >> ./iso/boot/grub/grub.cfg
	grub-mkrescue -o ./bin/os.iso ./iso
	rm -rf ./iso


./bin/boot.bin: ./src/boot/boot.asm
	nasm -f bin ./src/boot/boot.asm -o ./bin/boot.bin


./build/kernel.asm.o: ./src/kernel.asm
	nasm -f elf -g ./src/kernel.asm -o ./build/kernel.asm.o


./build/kernel.o: ./src/kernel.c
	i686-elf-gcc $(INCLUDES) $(FLAGS) -std=gnu99 -I/usr/include/python3.12 -c ./src/kernel.c -o ./build/kernel.o


./build/io/io.asm.o: ./src/utilities/io/io.asm
	nasm -f elf -g ./src/utilities/io/io.asm -o ./build/io/io.asm.o


# ==== FILES FOR PROCESS SCHEDULER ====
./build/gdt/gdt.asm.o: ./src/utilities/gdt/gdt.asm
	nasm -f elf -g ./src/utilities/gdt/gdt.asm -o ./build/gdt/gdt.asm.o


./build/gdt/gdt.o: ./src/utilities/gdt/gdt.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/gdt/gdt.c -o ./build/gdt/gdt.o


./build/task/tss.asm.o: ./src/utilities/task/tss.asm
	nasm -f elf -g ./src/utilities/task/tss.asm -o ./build/task/tss.asm.o


./build/task/task.o: ./src/utilities/task/task.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/task/task.c -o ./build/task/task.o


# ==== FILES FOR HEAP ====
./build/memory/kheap_creation.o: ./src/utilities/memory/heap/kheap_creation.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/memory/heap/kheap_creation.c -o ./build/memory/kheap_creation.o


./build/memory/heap_creation.o: ./src/utilities/memory/heap/heap_creation.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/memory/heap/heap_creation.c -o ./build/memory/heap_creation.o


./build/memory/malloc.o: ./src/utilities/memory/heap/malloc.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/memory/heap/malloc.c -o ./build/memory/malloc.o


# ==== FILES FOR FS and FILES FOR ACCESS DISK ==== 

./build/fs/pparser.o: ./src/utilities/fs/pparser.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/fs/pparser.c -o ./build/fs/pparser.o

./build/setup/setup.o: ./src/utilities/setup/setup.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/setup/setup.c -o ./build/setup/setup.o


./build/disk/disk.o: ./src/utilities/disk/disk.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/disk/disk.c -o ./build/disk/disk.o


./build/disk/streamer.o: ./src/utilities/disk/streamer.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/disk/streamer.c -o ./build/disk/streamer.o


./build/fs/file.o: ./src/utilities/fs/file.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/fs/file.c -o ./build/fs/file.o


./build/fs/fat/fat16.o: ./src/utilities/fs/fat/fat16.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/fs/fat/fat16.c -o ./build/fs/fat/fat16.o


# ==== FILES FOR PAGING ====

./build/memory/paging.o: ./src/utilities/memory/paging/paging.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/memory/paging/paging.c -o ./build/memory/paging.o


./build/memory/paging.asm.o: ./src/utilities/memory/paging/paging.asm
	nasm -f elf -g ./src/utilities/memory/paging/paging.asm -o ./build/memory/paging.asm.o


./build/memory/kpaging.o: ./src/utilities/memory/paging/kpaging.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/memory/paging/kpaging.c -o ./build/memory/kpaging.o


# ==== DEFINIZIONE LIBRERIE STANDARD ====

./build/conversion/conversion.o: ./src/utilities/conversion/conversion.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/conversion/conversion.c -o ./build/conversion/conversion.o


./build/stdlib/stdlib.o: ./src/utilities/stdlib/stdlib.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/stdlib/stdlib.c -o ./build/stdlib/stdlib.o


./build/string/string.o: ./src/utilities/string/string.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/string/string.c -o ./build/string/string.o


./build/atomic/atomic.o: ./src/utilities/atomic/atomic.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/atomic/atomic.c -o ./build/atomic/atomic.o


./build/patricia_tree/patricia_tree.o: ./src/utilities/patricia_tree/patricia_tree.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/patricia_tree/patricia_tree.c -o ./build/patricia_tree/patricia_tree.o


./build/dict/dict.o: ./src/utilities/dict/dict.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/dict/dict.c -o ./build/dict/dict.o

####


./build/shell/command.o: ./src/utilities/shell/command.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/command.c -o ./build/shell/command.o

./build/shell/reboot/reboot.o: ./src/utilities/shell/reboot/reboot.c
	mkdir -p ./build/shell/reboot
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/reboot/reboot.c -o ./build/shell/reboot/reboot.o

./build/shell/quit/quit.o: ./src/utilities/shell/quit/quit.c
	mkdir -p ./build/shell/quit
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/quit/quit.c -o ./build/shell/quit/quit.o

./build/shell/cls/cls.o: ./src/utilities/shell/cls/cls.c
	mkdir -p ./build/shell/cls
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/cls/cls.c -o ./build/shell/cls/cls.o

./build/shell/ifconfig/ifconfig.o: ./src/utilities/shell/ifconfig/ifconfig.c
	mkdir -p ./build/shell/ifconfig
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/ifconfig/ifconfig.c -o ./build/shell/ifconfig/ifconfig.o

./build/shell/gpuinfo/gpuinfo.o: ./src/utilities/shell/gpuinfo/gpuinfo.c
	mkdir -p ./build/shell/gpuinfo
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/gpuinfo/gpuinfo.c -o ./build/shell/gpuinfo/gpuinfo.o

./build/shell/audioinfo/audioinfo.o: 
	mkdir -p ./build/shell/audioinfo
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/audioinfo/audioinfo.c -o ./build/shell/audioinfo/audioinfo.o

./build/shell/beep/beep.o: ./src/utilities/shell/beep/beep.c
	mkdir -p ./build/shell/beep
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/beep/beep.c -o ./build/shell/beep/beep.o


./build/time/timer.o: ./src/utilities/time/timer.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/time/timer.c -o ./build/time/timer.o

./build/shell/reload_time/reload_time.o: ./src/utilities/shell/reload_time/reload_time.c
	mkdir -p ./build/shell/reload_time
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/reload_time/reload_time.c -o ./build/shell/reload_time/reload_time.o

./build/shell/arptable/arptable.o: ./src/utilities/shell/arptable/arptable.c
	mkdir -p ./build/shell/arptable
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/arptable/arptable.c -o ./build/shell/arptable/arptable.o

./build/shell/ping/ping.o: ./src/utilities/shell/ping/ping.c
	mkdir -p ./build/shell/ping
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/shell/ping/ping.c -o ./build/shell/ping/ping.o


./build/video/kprintf.o: ./src/utilities/video/kprintf.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/video/kprintf.c -o ./build/video/kprintf.o


./build/video/video.o: ./src/utilities/video/video.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/video/video.c -o ./build/video/video.o


./build/book/book.o: ./src/utilities/book/book.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/book/book.c -o ./build/book/book.o


./build/idt/body_int/master/pit.o: ./src/utilities/idt/body_int/master/pit.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/idt/body_int/master/pit.c -o ./build/idt/body_int/master/pit.o


./build/idt/body_int/master/input_keyboard.o: ./src/utilities/idt/body_int/master/input_keyboard.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/idt/body_int/master/input_keyboard.c -o ./build/idt/body_int/master/input_keyboard.o


./build/time/tsc/tsc.o: ./src/utilities/time/tsc/tsc.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/time/tsc/tsc.c -o ./build/time/tsc/tsc.o


./build/drivers/rtc.o: ./src/utilities/drivers/rtc.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/drivers/rtc.c -o ./build/drivers/rtc.o


./build/idt/idt.asm.o: ./src/utilities/idt/idt.asm
	nasm -f elf -g ./src/utilities/idt/idt.asm -o ./build/idt/idt.asm.o


./build/idt/idt.o: ./src/utilities/idt/idt.c
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/idt/idt.c -o ./build/idt/idt.o

####

### SYSCALLS
./build/idt/body_int/syscalls/write/write.o: ./src/utilities/idt/body_int/syscalls/write/write.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/idt/body_int/syscalls/write/write.c -o ./build/idt/body_int/syscalls/write/write.o


./build/idt/body_int/syscalls/reboot/reboot.o: ./src/utilities/idt/body_int/syscalls/reboot/reboot.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/idt/body_int/syscalls/reboot/reboot.c -o ./build/idt/body_int/syscalls/reboot/reboot.o


./build/idt/body_int/syscalls/syscall.o: ./src/utilities/idt/body_int/syscalls/syscall.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/idt/body_int/syscalls/syscall.c -o ./build/idt/body_int/syscalls/syscall.o


# ==== PCI ====
./build/pci/pci.o: ./src/utilities/pci/pci.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/pci/pci.c -o ./build/pci/pci.o

# ==== NET ====
./build/net/net.o: ./src/utilities/net/net.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/net/net.c -o ./build/net/net.o

./build/net/ethernet/ethernet.o: ./src/utilities/net/ethernet/ethernet.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/net/ethernet/ethernet.c -o ./build/net/ethernet/ethernet.o

./build/net/ethernet/arp/arp.o: ./src/utilities/net/ethernet/arp/arp.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/net/ethernet/arp/arp.c -o ./build/net/ethernet/arp/arp.o

./build/net/internet/internet.o: ./src/utilities/net/internet/internet.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/net/internet/internet.c -o ./build/net/internet/internet.o

./build/net/internet/icmp/icmp.o: ./src/utilities/net/internet/icmp/icmp.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/net/internet/icmp/icmp.c -o ./build/net/internet/icmp/icmp.o


# ==== NET DRIVER ====
./build/drivers/rtl8139.o: ./src/utilities/drivers/rtl8139.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/drivers/rtl8139.c -o ./build/drivers/rtl8139.o


./build/drivers/e1000.o: ./src/utilities/drivers/e1000.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/drivers/e1000.c -o ./build/drivers/e1000.o

# ==== GPU ====
./build/video/gpu.o: ./src/utilities/video/gpu.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/video/gpu.c -o ./build/video/gpu.o


# ==== GPU DRIVER ====

./build/drivers/virtio_gpu.o: ./src/utilities/drivers/virtio_gpu.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/drivers/virtio_gpu.c -o ./build/drivers/virtio_gpu.o

./build/drivers/bochs_vbe.o: ./src/utilities/drivers/bochs_vbe.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/drivers/bochs_vbe.c -o ./build/drivers/bochs_vbe.o


# ==== MULTIMEDIA DRIVERS ====

./build/drivers/ac97.o: ./src/utilities/drivers/ac97.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/drivers/ac97.c -o ./build/drivers/ac97.o


./build/audio/audio.o: ./src/utilities/audio/audio.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/audio/audio.c -o ./build/audio/audio.o


# ==== Markov ====
./build/markov/markov.o: ./src/utilities/markov/markov.c
	i686-elf-gcc $(INCLUDES) -I./src/video $(FLAGS) -std=gnu99 -c ./src/utilities/markov/markov.c -o ./build/markov/markov.o


# ==== TEST INT80H syscall ====
./build/test_int80h.asm.o: ./src/test_int80h.asm
	nasm -f elf -g ./src/test_int80h.asm -o ./build/test_int80h.asm.o

####

# ==== FILE X ENIGMA ALG ====
./build/enigma/enigma.o: ./src/utilities/enigma/enigma.c
	# nasm -f elf -g ./src/utilities/enigma/enigma.asm -o ./build/enigma/enigma.o
	i686-elf-gcc $(INCLUDES) -I./src/stdlib $(FLAGS) -std=gnu99 -c ./src/utilities/enigma/enigma.c -o ./build/enigma/enigma.o

####

link_tap0:
	sudo ip tuntap add dev tap0 mode tap user $USER
	sudo ip link set tap0 up


AUDIO ?= wav,path=audio.wav


run:
	sudo qemu-system-x86_64 \
		-monitor unix:/tmp/qemu-mon.sock,server,nowait \
		-hda ./bin/os.bin \
		-audiodev $(AUDIO),id=snd0 \
		-device AC97,audiodev=snd0 \
		-rtc base=localtime \
		-netdev user,id=n1 \
		-netdev user,id=n2,net=10.0.3.0/24 \
		-device rtl8139,netdev=n1 \
		-device e1000,netdev=n2 \
		-object filter-dump,id=f1,netdev=n1,file=rtl8139.pcap \
		-object filter-dump,id=f2,netdev=n2,file=e1000.pcap \
		-vga std \
		-d guest_errors,unimp


wireshark:
	"/mnt/c/Program Files/Wireshark/Wireshark.exe" "$$(wslpath -w $(CURDIR)/rtl8139.pcap)" &
	"/mnt/c/Program Files/Wireshark/Wireshark.exe" "$$(wslpath -w $(CURDIR)/e1000.pcap)" &


generate_int: ./src/utilities/idt/body_int/syscalls/generate_base_syscall.py
	python3 ./src/utilities/idt/body_int/syscalls/generate_base_syscall.py


clean:
	clear
	rm -rf ./bin/boot.bin
	rm -rf ./bin/kernel.bin
	rm -rf ./bin/os.bin
	rm -rf ${FILES}
	rm -rf ./build/kernel
	rm -rf packets.pcap
