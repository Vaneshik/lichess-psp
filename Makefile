TARGET = psp-lichess
OBJS = src/main.o src/screens.o src/draw.o src/assets.o src/network.o src/saved.o src/sign_in.o \
       src/third_party/qrcodegen.o src/core.o src/chess.o src/rtc_time.o src/game_options.o
CFLAGS = -O2 -G0 -Wall -Wextra -Werror -std=gnu99 -MMD -MP
CPPFLAGS += $(EXTRA_CPPFLAGS)
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)
LDFLAGS = -Wl,--wrap=time,--wrap=clock_gettime,--wrap=gettimeofday
LIBS = -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lpng -lz -lpthreadglue -lpthread -lcglue -lm -lc -lpspsdk -lpspdebug -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpsputility -lpspnet_apctl -lpspnet_inet -lpspnet_resolver -lpspnet -lpsprtc -lpspchnnlsv
EXTRA_TARGETS = EBOOT.PBP
EXTRA_CLEAN = $(OBJS:.o=.d)
PSP_EBOOT_TITLE = Lichess PSP
PSP_EBOOT_ICON = assets/icon.png
PSP_EBOOT_PIC1 = assets/cover.png
BUILD_PRX = 1
PSP_FW_VERSION = 660
PSP_LARGE_MEMORY = 0
HOST_CC ?= cc
HOST_CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Werror
ifneq ($(MAKECMDGOALS),test)
PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
src/assets.o: assets/knight.png assets/pieces.png assets/icons.png assets/roboto.bin
EBOOT.PBP: $(PSP_EBOOT_ICON) $(PSP_EBOOT_PIC1)
-include $(OBJS:.o=.d)
endif
.PHONY: test package
test:
	mkdir -p build/tests
	$(HOST_CC) $(HOST_CFLAGS) -Isrc tests/core_test.c src/core.c src/chess.c -o build/tests/core-test
	./build/tests/core-test
	$(HOST_CC) $(HOST_CFLAGS) -Isrc tests/lobby_test.c src/core.c src/chess.c src/game_options.c -o build/tests/lobby-test
	./build/tests/lobby-test
	$(HOST_CC) $(HOST_CFLAGS) -D_POSIX_C_SOURCE=200809L -Isrc tests/saved_test.c src/saved.c src/core.c src/chess.c -o build/tests/saved-test
	./build/tests/saved-test
ifeq ($(shell uname -s),Darwin)
# Apple ld lacks --wrap. Give just the test caller and the broken libc their
# corresponding symbol names. The PSP and Linux builds use the real linker flags.
	$(HOST_CC) $(HOST_CFLAGS) -Itests/rtc_stubs -Dtime=__wrap_time -Dclock_gettime=__wrap_clock_gettime -Dgettimeofday=__wrap_gettimeofday -c tests/rtc_time_test.c -o build/tests/rtc-caller.o
	$(HOST_CC) $(HOST_CFLAGS) -Dtime=__real_time -c tests/rtc_broken_libc.c -o build/tests/rtc-libc.o
	$(HOST_CC) $(HOST_CFLAGS) -Itests/rtc_stubs src/rtc_time.c build/tests/rtc-caller.o build/tests/rtc-libc.o -o build/tests/rtc-test
else
	$(HOST_CC) $(HOST_CFLAGS) -Itests/rtc_stubs tests/rtc_time_test.c tests/rtc_broken_libc.c src/rtc_time.c -Wl,--wrap=time,--wrap=clock_gettime,--wrap=gettimeofday -o build/tests/rtc-test
endif
	./build/tests/rtc-test
package: all
	python3 tools/package.py
