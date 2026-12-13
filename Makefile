QCC    = qcc -Vgcc_ntox86_64
CFLAGS = -Wall -Wextra -O2 -std=gnu11 -Isrc
HDR    = src/proto.h src/policy.h src/domains.h

all: wh_super whctl wh_campaign

wh_super: src/super.c $(HDR)
	$(QCC) $(CFLAGS) -o $@ src/super.c
whctl: src/whctl.c $(HDR)
	$(QCC) $(CFLAGS) -o $@ src/whctl.c
wh_campaign: src/campaign.c $(HDR)
	$(QCC) $(CFLAGS) -o $@ src/campaign.c

clean:
	rm -f wh_super whctl wh_campaign

.PHONY: all clean
