# 3DS麻雀 - ホスト側ビルド (ロジック核のテストとシミュレーション)
# 3DS 実機向けビルドは app-3ds/ (devkitPro が必要) を参照。

CC      = gcc
CFLAGS  = -std=c99 -Wall -Wextra -O2 -Icore

CORE    = core/gacha.c core/mahjong.c core/game.c core/assist.c core/custom_yaku.c core/nanikiru.c core/machiate.c core/shanten34.c core/ho17.c core/solo.c core/replay.c

all: test test_game test_simscore test_custom_yaku test_nanikiru test_machiate test_ho17 test_solo test_replay test_multi test_gacha test_yakuman_fx test_update_game sim_cpu

test: tests/test_mahjong.c core/mahjong.c core/custom_yaku.c core/assist.c core/mahjong.h core/custom_yaku.h core/assist.h
	$(CC) $(CFLAGS) -o $@ tests/test_mahjong.c core/mahjong.c core/simscore.c core/custom_yaku.c core/assist.c

test_game: tests/test_game.c $(CORE) core/mahjong.h core/game.h core/custom_yaku.h
	$(CC) $(CFLAGS) -o $@ tests/test_game.c $(CORE) core/simscore.c

test_simscore: tests/test_simscore.c core/simscore.c core/mahjong.c core/custom_yaku.c core/simscore.h core/mahjong.h core/custom_yaku.h
	$(CC) $(CFLAGS) -o $@ tests/test_simscore.c core/simscore.c core/mahjong.c core/custom_yaku.c

test_custom_yaku: tests/test_custom_yaku.c $(CORE) core/simscore.c core/mahjong.h core/game.h core/simscore.h core/custom_yaku.h
	$(CC) $(CFLAGS) -o $@ tests/test_custom_yaku.c $(CORE) core/simscore.c

test_nanikiru: tests/test_nanikiru.c core/nanikiru.c core/shanten34.c core/assist.c core/mahjong.c core/custom_yaku.c core/nanikiru.h core/shanten34.h core/assist.h core/mahjong.h
	$(CC) $(CFLAGS) -o $@ tests/test_nanikiru.c core/nanikiru.c core/shanten34.c core/assist.c core/mahjong.c core/simscore.c core/custom_yaku.c

test_machiate: tests/test_machiate.c core/machiate.c core/shanten34.c core/machiate.h core/shanten34.h
	$(CC) $(CFLAGS) -o $@ tests/test_machiate.c core/machiate.c core/shanten34.c

test_ho17: tests/test_ho17.c core/ho17.c core/simscore.c core/shanten34.c core/mahjong.c core/custom_yaku.c core/ho17.h core/simscore.h core/shanten34.h
	$(CC) $(CFLAGS) -o $@ tests/test_ho17.c core/ho17.c core/simscore.c core/shanten34.c core/mahjong.c core/custom_yaku.c

test_solo: tests/test_solo.c core/solo.c core/simscore.c core/mahjong.c core/custom_yaku.c core/solo.h core/simscore.h
	$(CC) $(CFLAGS) -o $@ tests/test_solo.c core/solo.c core/simscore.c core/mahjong.c core/custom_yaku.c

sim_cpu: sim/sim.c core/mahjong.c core/custom_yaku.c core/mahjong.h core/custom_yaku.h
	$(CC) $(CFLAGS) -o $@ sim/sim.c core/mahjong.c core/simscore.c core/custom_yaku.c

check: test test_game test_simscore test_custom_yaku test_nanikiru test_machiate test_ho17 test_solo test_replay test_multi test_gacha test_yakuman_fx test_update_game sim_cpu
	./test
	./test_game
	./test_simscore
	./test_custom_yaku
	./test_nanikiru
	./test_machiate
	./test_ho17
	./test_solo
	./test_replay
	./test_multi
	./test_gacha
	./test_yakuman_fx
	./test_update_game
	./sim_cpu 200

clean:
	rm -f test test_game test_simscore test_custom_yaku test_nanikiru test_machiate test_ho17 test_solo test_replay test_multi test_gacha test_yakuman_fx test_update_game sim_cpu test_replay_data.txt

.PHONY: all check clean

test_replay: tests/test_replay.c core/replay.c core/replay.h core/game.c core/mahjong.c core/custom_yaku.c core/assist.c core/simscore.c
	$(CC) $(CFLAGS) -o $@ tests/test_replay.c core/gacha.c core/mahjong.c core/game.c core/assist.c core/custom_yaku.c core/simscore.c core/replay.c

test_multi: tests/test_multi.c core/multi.c core/multi.h core/simscore.c core/shanten34.c core/mahjong.c core/custom_yaku.c
	$(CC) $(CFLAGS) -o $@ tests/test_multi.c core/gacha.c core/multi.c core/simscore.c core/shanten34.c core/mahjong.c core/custom_yaku.c

test_gacha: tests/test_gacha.c core/gacha.c core/gacha.h
	$(CC) $(CFLAGS) -o $@ tests/test_gacha.c core/gacha.c

test_yakuman_fx: tests/test_yakuman_fx.c core/yakuman_fx.h
	$(CC) $(CFLAGS) -o $@ tests/test_yakuman_fx.c

test_update_game: tests/test_update_game.c core/update_game.h
	$(CC) $(CFLAGS) -o $@ tests/test_update_game.c
