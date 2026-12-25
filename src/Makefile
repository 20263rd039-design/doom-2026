# DOOM for macOS. Needs only the Xcode command line tools.
CC      = clang
# MacOSX.sdk is the SDK that matches the installed linker.
CLTSDK  = /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
ifneq ($(wildcard $(CLTSDK)),)
export SDKROOT = $(CLTSDK)
endif
WARN    = -Wall -Wno-parentheses -Wno-unused -Wno-dangling-else -Wno-implicit-int \
	  -Wno-deprecated-non-prototype -Wno-deprecated-declarations -Wno-enum-compare \
	  -Wno-absolute-value -Wno-invalid-source-encoding -Wno-sometimes-uninitialized
# The 1997 code relies on wrapping integers and type punning.
COMMON  = -std=gnu89 -DNORMALUNIX -fno-strict-aliasing -fwrapv $(WARN)
CFLAGS  = -O3 -g
LIBS    = -framework Cocoa -framework QuartzCore -framework Metal -framework ImageIO -framework CoreGraphics -framework CoreText -framework AVFoundation -framework Speech -framework NaturalLanguage -framework AudioToolbox -framework CoreFoundation
ENGINE  = $(filter-out mac_audio.c mac_test.c mac_parallel.c,$(wildcard *.c))
O       = build
OBJS    = $(ENGINE:%.c=$(O)/%.o) $(O)/mac_audio.o $(O)/mac_video.o $(O)/mac_parallel.o $(O)/mac_hd.o $(O)/mac_models.o $(O)/mac_voz.o
T       = build-test
TFLAGS  = -O1 -g -DDOOM_TEST -fsanitize=address,undefined -fno-sanitize=shift,alignment
TOBJS   = $(ENGINE:%.c=$(T)/%.o) $(T)/mac_test.o $(T)/mac_parallel.o

doom: $(OBJS)
	$(CC) -o $@ $(OBJS) $(LIBS)
doom-test: $(TOBJS)
	$(CC) -fsanitize=address,undefined -o $@ $(TOBJS)
# Headless and optimized, to measure frame times.
doom-bench: $(filter-out $(O)/mac_audio.o $(O)/mac_video.o $(O)/mac_hd.o $(O)/mac_models.o $(O)/mac_voz.o,$(OBJS)) mac_test.c
	$(CC) $(COMMON) $(CFLAGS) -o $@ $^
# The same with the modern renderer.
doom-hdbench: $(filter-out $(O)/mac_audio.o $(O)/mac_video.o $(O)/mac_voz.o,$(OBJS)) mac_test.c mac_hdbench.m
	$(CC) $(COMMON) $(CFLAGS) -DHDBENCH -c mac_test.c -o $(O)/hdtest.o
	$(CC) -fobjc-arc $(CFLAGS) $(WARN) -c mac_hdbench.m -o $(O)/hdbench.o
	$(CC) -o $@ $(filter-out $(O)/mac_audio.o $(O)/mac_video.o $(O)/mac_voz.o,$(OBJS)) $(O)/hdtest.o $(O)/hdbench.o $(LIBS)
$(O)/mac_voz.o: mac_voz.m voz.h | $(O)
	$(CC) -fobjc-arc $(CFLAGS) $(WARN) -c $< -o $@
$(O)/mac_models.o: mac_models.m mac_hd.h hd.h hd_types.h | $(O)
	$(CC) -fobjc-arc $(CFLAGS) $(WARN) -c $< -o $@
$(O)/hd_source.metal: hd_types.h hd_shaders.metal | $(O)
	sed 's/@/ /g' hd_types.h > $@
	cat hd_shaders.metal >> $@
$(O)/mac_hd.o: mac_hd.m mac_hd.h hd.h $(O)/hd_source.metal
	$(CC) -fobjc-arc $(CFLAGS) $(WARN) -c $< -o $@
$(O)/mac_parallel.o: mac_parallel.c mac_host.h | $(O)
	$(CC) -std=gnu11 $(CFLAGS) $(WARN) -c $< -o $@
$(T)/mac_parallel.o: mac_parallel.c mac_host.h | $(T)
	$(CC) -std=gnu11 $(TFLAGS) $(WARN) -c $< -o $@
$(O)/mac_audio.o: mac_audio.c mac_host.h | $(O)
	$(CC) -std=gnu11 $(CFLAGS) $(WARN) -c $< -o $@
$(O)/mac_video.o: mac_video.m mac_host.h | $(O)
	$(CC) -fobjc-arc $(CFLAGS) $(WARN) -c $< -o $@
$(O)/%.o: %.c $(wildcard *.h) | $(O)
	$(CC) $(COMMON) $(CFLAGS) -c $< -o $@
$(T)/%.o: %.c $(wildcard *.h) | $(T)
	$(CC) $(COMMON) $(TFLAGS) -c $< -o $@
$(O) $(T):
	mkdir -p $@
clean:
	rm -rf $(O) $(T) doom doom-test doom-bench
.PHONY: clean
