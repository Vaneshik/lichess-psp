TARGET = psp-lichess
OBJS = src/main.o src/network.o src/core.o src/rtc_time.o src/game_options.o
CFLAGS = -O2 -G0 -Wall -Wextra -Werror -std=gnu99 -MMD -MP
CPPFLAGS += $(EXTRA_CPPFLAGS)
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)
LDFLAGS = -Wl,--wrap=time,--wrap=clock_gettime,--wrap=gettimeofday
LIBS = -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lpthreadglue -lpthread -lcglue -lm -lc -lpspsdk -lpspdebug -lpspdisplay -lpspctrl -lpsppower -lpsputility -lpspnet_apctl -lpspnet_inet -lpspnet_resolver -lpspnet -lpsprtc
EXTRA_TARGETS = EBOOT.PBP
EXTRA_CLEAN = $(OBJS:.o=.d)
PSP_EBOOT_TITLE = Lichess PSP
BUILD_PRX = 1
PSP_FW_VERSION = 660
PSP_LARGE_MEMORY = 0
HOST_CC ?= cc
HOST_CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Werror
ifneq ($(MAKECMDGOALS),test)
PSPSDK := $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
-include $(OBJS:.o=.d)
endif
.PHONY: test package
test:
	mkdir -p build/tests
	$(HOST_CC) $(HOST_CFLAGS) -Isrc tests/core_test.c src/core.c -o build/tests/core-test
	./build/tests/core-test
	$(HOST_CC) $(HOST_CFLAGS) -Isrc tests/lobby_test.c src/core.c src/game_options.c -o build/tests/lobby-test
	./build/tests/lobby-test
	$(HOST_CC) $(HOST_CFLAGS) -Itests/rtc_stubs tests/rtc_time_test.c tests/rtc_broken_libc.c src/rtc_time.c -Wl,--wrap=time,--wrap=clock_gettime,--wrap=gettimeofday -o build/tests/rtc-test
	./build/tests/rtc-test
package: all
	python3 tools/package.py
