10 REM HEDGEHOG CROSSING - bring the hedgehogs home across two roads and
20 REM a railway. 320x240 graphics, 16 colors. Arrows (or W A S D) move,
30 REM Space or P pause, Esc or Q quit, F shows the frames per second (about
35 REM 30 at most). Unix: ebasic -L -g 320x240 -o h.png hedgehog
40 DEFINT A-Z: RANDOMIZE TIMER
50 DIM RT(14), LR(7), LD(7), LS!(7), LB!(7), LN(7), LL(7), LC(7), SP(7)
60 DIM VX(7, 3), FR(7), BU(4), SG(9)
70 FOR I = 0 TO 14: READ RT(I): NEXT
80 FOR L = 0 TO 7: READ LR(L), LD(L), LB!(L), LN(L), LL(L), LC(L): SP(L) = 384 \ LN(L): NEXT
90 FOR I = 0 TO 9: READ SG(I): NEXT
91 REM the text on the display too, where CONSOLE exists (boards with one)
92 ON ERROR GOTO 98: C1 = CONSOLE: IF C1 = 0 THEN CONSOLE "LCD"
94 ON ERROR GOTO 0: GOTO 100
98 C1 = -1: RESUME 94
100 PRINT CHR$(27); "[?25l";: HI! = 0
110 REM ---- title
120 SC! = 0: LI = 3: LV = 1: GOSUB 2000: GOSUB 7000
125 LINE (24, 56)-(295, 143), 0, BF: LINE (26, 58)-(293, 141), 14, B
130 COLOR 14, 0: LOCATE 9, 11: PRINT "  HEDGEHOG CROSSING  ";
140 COLOR 15, 0: LOCATE 11, 6: PRINT " Bring five hedgehogs home, ";
150 LOCATE 12, 6: PRINT " safe from cars and trains.  ";
160 LOCATE 14, 6: PRINT " Arrows move, Space pauses,";
165 LOCATE 15, 6: PRINT " Esc quits.";
170 COLOR 10, 0: LOCATE 17, 10: PRINT " Press Enter to start ";
180 K$ = INKEY$: IF K$ = "" THEN SLEEP .05: GOTO 180
190 IF K$ = CHR$(27) OR K$ = "q" OR K$ = "Q" THEN 990
200 IF K$ <> CHR$(13) AND K$ <> " " THEN 180
300 REM ---- new game
310 SC! = 0: LI = 3: LV = 1: FOR I = 0 TO 4: BU(I) = 0: NEXT
320 GOSUB 8500: GOSUB 2000: GOSUB 7000: GOSUB 3000
330 T0! = TIMER: NF! = 0: TS = 0: TN! = 3 + RND * 4: LO = -1: FC = 0: FT! = 0
400 REM ---- a frame: vehicles, train, keys
410 T! = TIMER - T0!
420 FOR L = 0 TO 7
430 Y = LR(L) * 16: W = LL(L): B! = LS!(L) * T! * LD(L) + L * 37
440 Q = B! - INT(B! / 384) * 384 - 64
450 FOR I = 0 TO LN(L) - 1
460 NX = Q + I * SP(L): IF NX >= 320 THEN NX = NX - 384
470 OX = VX(L, I): IF NX = OX AND FR(L) = 0 THEN 520
480 D = NX - OX: IF D > 0 AND D < W THEN LINE (OX, Y + 3)-(NX - 1, Y + 12), 8, BF ELSE IF D < 0 AND -D < W THEN LINE (NX + W, Y + 3)-(OX + W - 1, Y + 12), 8, BF ELSE LINE (OX, Y + 3)-(OX + W - 1, Y + 12), 8, BF
490 LINE (NX, Y + 3)-(NX + W - 1, Y + 12), LC(L), BF
500 IF LD(L) > 0 THEN LINE (NX + W - 9, Y + 4)-(NX + W - 5, Y + 11), 1, BF ELSE LINE (NX + 4, Y + 4)-(NX + 8, Y + 11), 1, BF
510 IF W > 36 THEN IF LD(L) > 0 THEN LINE (NX + W - 14, Y + 3)-(NX + W - 13, Y + 12), 0, BF ELSE LINE (NX + 12, Y + 3)-(NX + 13, Y + 12), 0, BF
520 VX(L, I) = NX
530 IF LR(L) = PR THEN IF NX < PX + 13 AND NX + W > PX + 3 THEN DE = 1
540 NEXT I: FR(L) = 0: NEXT L
550 GOSUB 6000
560 IF DE THEN GOSUB 4000: IF LI = 0 THEN 900
570 K$ = INKEY$: IF K$ <> "" THEN GOSUB 600: IF QU THEN 990
585 FC = FC + 1: IF FS AND T! >= FT! THEN FT! = T! + 1: DG = FC \ 10 MOD 10: DX = 180: DY = 2: DC = 10: GOSUB 7100: DG = FC MOD 10: DX = 191: GOSUB 7100: FC = 0
590 WT! = NF! - TIMER: IF WT! > 0 THEN SLEEP WT!
595 NF! = TIMER + .03: GOTO 410
600 REM ---- a key: arrows give CHR$(0) + H, P, K or M
610 IF LEN(K$) = 2 THEN K = INSTR("HPKM", RIGHT$(K$, 1)) ELSE K = INSTR("WSADwsad", K$): IF K > 4 THEN K = K - 4
620 IF K$ = CHR$(27) OR K$ = "q" OR K$ = "Q" THEN QU = 1: RETURN
630 IF K$ = " " OR K$ = "p" OR K$ = "P" THEN GOSUB 4500: RETURN
635 IF K$ = "f" OR K$ = "F" THEN FS = 1 - FS: FC = 0: FT! = T! + 1: LINE (180, 0)-(199, 15), 0, BF: RETURN
640 IF K = 0 THEN RETURN
650 NC = PC - (K = 4) + (K = 3): NR = PR - (K = 2) + (K = 1)
660 IF NC < 0 OR NC > 19 OR NR > 14 THEN RETURN
670 IF NR > 1 THEN 700
680 BI = (NC - 2) \ 4: IF (NC - 2) MOD 4 OR NC < 2 THEN RETURN
690 IF BU(BI) THEN RETURN ELSE 800
700 R = PR: X0 = PX: X1 = PX + 15: GOSUB 5000: GOSUB 5500
710 PC = NC: PR = NR: PX = PC * 16: PY = PR * 16: GOSUB 3100
720 IF PR < MR THEN MR = PR: SC! = SC! + 10: GOSUB 7000
730 RETURN
800 REM ---- home: the burrow is taken, a new hedgehog starts
810 R = PR: X0 = PX: X1 = PX + 15: GOSUB 5000: GOSUB 5500
820 BU(BI) = 1: PX = NC * 16: PY = 16: GOSUB 3100: BEEP
830 SC! = SC! + 50: H = 0: FOR I = 0 TO 4: H = H + BU(I): NEXT
840 IF H < 5 THEN GOSUB 7000: GOSUB 3000: RETURN
850 REM all five home: the next level, faster
860 FOR I = 1 TO 3: BEEP: SLEEP .15: NEXT
870 SC! = SC! + 200: LV = LV + 1: FOR I = 0 TO 4: BU(I) = 0: NEXT
880 R = 1: X0 = 0: X1 = 319: GOSUB 5000: GOSUB 8500: GOSUB 7000: GOSUB 3000
890 T0! = TIMER: TS = 0: TN! = 2 + RND * 4: R = 7: GOSUB 5000: LO = -1: LINE (303, 128)-(310, 134), 0, BF: RETURN
900 REM ---- game over
910 IF SC! > HI! THEN HI! = SC!
920 COLOR 15, 4: LOCATE 14, 15: PRINT " GAME  OVER ";
930 COLOR 14, 0: LOCATE 16, 13: PRINT " Best:"; HI!; " ";
940 SLEEP 1: K$ = INKEY$: WHILE K$ <> "": K$ = INKEY$: WEND
950 K$ = INKEY$: IF K$ = "" THEN SLEEP .05: GOTO 950
960 IF K$ = CHR$(27) OR K$ = "q" OR K$ = "Q" THEN 990
970 GOTO 300
990 COLOR 7, 0: CLS: PRINT CHR$(27); "[?25h";: IF C1 = 0 THEN CONSOLE "SERIAL"
995 END
2000 REM ---- the whole scene
2010 COLOR 7, 0: CLS: X0 = 0: X1 = 319
2020 FOR R = 0 TO 14: GOSUB 5000: NEXT
2030 FOR R = 2 TO 8 STEP 2: FOR C = 0 TO 19
2040 IF RT(R) = 2 AND (C * 7 + R * 3) MOD 5 = 0 THEN X = C * 16: Y = R * 16: GOSUB 5300
2050 NEXT C, R
2060 LINE (303, 128)-(310, 134), 0, BF
2070 FOR L = 0 TO 7: FOR I = 0 TO 3: VX(L, I) = -999: NEXT I, L
2080 RETURN
3000 REM ---- a new hedgehog at the start
3010 PC = 9: PR = 14: PX = 144: PY = 224: MR = 14: DE = 0
3100 REM draws the hedgehog at PX, PY
3110 LINE (PX + 2, PY + 5)-(PX + 13, PY + 14), 6, BF
3120 LINE (PX + 4, PY + 4)-(PX + 11, PY + 4), 6
3130 PSET (PX + 4, PY + 8), 0: PSET (PX + 8, PY + 7), 0: PSET (PX + 11, PY + 9), 0
3140 PSET (PX + 5, PY + 12), 0: PSET (PX + 10, PY + 12), 0: PSET (PX + 7, PY + 10), 0
3150 LINE (PX + 6, PY + 1)-(PX + 9, PY + 5), 14, BF
3160 PSET (PX + 7, PY), 0: PSET (PX + 8, PY), 0: PSET (PX + 6, PY + 3), 0: PSET (PX + 9, PY + 3), 0
3170 RETURN
4000 REM ---- hit: three flashes, one hedgehog less
4010 FOR J = 1 TO 3
4020 LINE (PX + 2, PY + 2)-(PX + 13, PY + 13), 12, BF: BEEP: SLEEP .12
4030 GOSUB 3100: SLEEP .12
4040 NEXT
4050 R = PR: X0 = PX: X1 = PX + 15: GOSUB 5000: GOSUB 5500
4060 LI = LI - 1: GOSUB 7000: IF LI THEN GOSUB 3000
4070 T0! = T0! + .75: DE = 0: RETURN
4500 REM ---- pause
4510 P! = TIMER: COLOR 15, 1: LOCATE 15, 16: PRINT " PAUSED ";
4520 K$ = INKEY$: IF K$ = "" THEN SLEEP .05: GOTO 4520
4530 T0! = T0! + TIMER - P!: NF! = 0
4540 R = 7: X0 = 0: X1 = 319: GOSUB 5000: TQ = -999
4550 IF PR = 7 THEN GOSUB 3100
4570 RETURN
5000 REM ---- background of row R from X0 to X1
5010 Y = R * 16: ON RT(R) + 1 GOTO 5020, 5030, 5040, 5050, 5100, 5150
5020 LINE (X0, Y)-(X1, Y + 15), 0, BF: RETURN
5030 LINE (X0, Y)-(X1, Y + 15), 2, BF
5035 FOR I = 0 TO 4: X = 32 + I * 64: IF X + 15 >= X0 AND X <= X1 THEN GOSUB 5250
5038 NEXT: RETURN
5040 LINE (X0, Y)-(X1, Y + 15), 10, BF
5042 IF X1 - X0 = 15 THEN C = X0 \ 16: IF (C * 7 + R * 3) MOD 5 = 0 THEN X = X0: GOSUB 5300
5045 IF R = 8 AND X1 >= 303 THEN LINE (306, 133)-(307, 143), 7, BF: LO = -1
5048 RETURN
5050 LINE (X0, Y)-(X1, Y + 15), 8, BF
5060 IF RT(R - 1) <> 3 THEN LINE (X0, Y)-(X1, Y + 1), 14, BF ELSE FOR X = (X0 \ 16) * 16 TO X1 STEP 16: LINE (X + 4, Y)-(X + 11, Y), 7: NEXT
5070 IF RT(R + 1) <> 3 THEN LINE (X0, Y + 14)-(X1, Y + 15), 14, BF
5080 RETURN
5100 LINE (X0, Y)-(X1, Y + 15), 6, BF
5110 FOR X = (X0 \ 8) * 8 TO X1 STEP 8: LINE (X, Y + 3)-(X + 3, Y + 12), 0, BF: NEXT
5120 LINE (X0, Y + 5)-(X1, Y + 5), 15: LINE (X0, Y + 10)-(X1, Y + 10), 15: RETURN
5150 LINE (X0, Y)-(X1, Y + 15), 7, BF
5160 FOR X = (X0 \ 16) * 16 TO X1 STEP 16: LINE (X, Y)-(X, Y + 15), 8: NEXT: RETURN
5250 REM a burrow at X, Y, with its sleeping hedgehog if taken
5260 LINE (X + 1, Y + 2)-(X + 14, Y + 15), 6, BF: LINE (X + 3, Y + 5)-(X + 12, Y + 15), 0, BF
5270 IF BU(I) THEN H1 = PX: H2 = PY: PX = X: PY = Y: GOSUB 3100: PX = H1: PY = H2
5280 RETURN
5300 REM a tuft of grass and a flower at X, Y
5310 LINE (X + 3, Y + 9)-(X + 3, Y + 12), 2: LINE (X + 5, Y + 8)-(X + 5, Y + 12), 2
5320 PSET (X + 11, Y + 5), 14: PSET (X + 10, Y + 4), 15: PSET (X + 12, Y + 4), 15: PSET (X + 10, Y + 6), 15: PSET (X + 12, Y + 6), 15
5330 RETURN
5500 REM the vehicles of row R are drawn again at the next frame
5510 FOR L = 0 TO 7: IF LR(L) = R THEN FR(L) = 1
5520 NEXT: IF R = 7 THEN TF = 1
5530 RETURN
6000 REM ---- the train: waits, warns with the lamp, then crosses
6010 IF TS = 0 THEN IF T! >= TN! THEN TS = 1: TN! = T! + 1.5 ELSE RETURN
6020 LA = (INT(T! * 4) MOD 2) * 12: IF LA <> LO THEN LO = LA: LINE (303, 128)-(310, 134), LA, BF
6030 IF TS = 1 THEN IF T! < TN! THEN RETURN ELSE TS = 2: TB! = T!: TD = 1 + 2 * (RND < .5): TQ = -999: TW = 150
6040 B! = (T! - TB!) * TV!: Y = 112
6050 IF TD > 0 THEN NX = B! - TW ELSE NX = 320 - B!
6060 IF (TD > 0 AND NX >= 320) OR (TD < 0 AND NX + TW <= 0) THEN TS = 0: TN! = T! + 3 + RND * 5: R = 7: X0 = 0: X1 = 319: GOSUB 5000: LO = -1: LINE (303, 128)-(310, 134), 0, BF: IF PR = 7 THEN GOSUB 3100
6065 IF TS = 0 THEN RETURN
6070 IF NX = TQ AND TF = 0 THEN 6110
6080 R = 7: IF TD > 0 THEN X0 = TQ: X1 = NX - 1 ELSE X0 = NX + TW: X1 = TQ + TW - 1
6090 IF TQ > -999 AND X1 >= X0 THEN GOSUB 5000
6100 LINE (NX, Y + 2)-(NX + TW - 1, Y + 13), 4, BF: LINE (NX, Y + 7)-(NX + TW - 1, Y + 8), 15, BF: LINE (NX + 49, Y + 2)-(NX + 50, Y + 13), 6, BF: LINE (NX + 99, Y + 2)-(NX + 100, Y + 13), 6, BF
6105 IF TD > 0 THEN LINE (NX + TW - 8, Y + 3)-(NX + TW - 3, Y + 6), 1, BF ELSE LINE (NX + 2, Y + 3)-(NX + 7, Y + 6), 1, BF
6110 TQ = NX: TF = 0: IF PR = 7 AND NX < PX + 13 AND NX + TW > PX + 3 THEN DE = 1
6120 RETURN
7000 REM ---- the status line: score, level, hedgehogs left
7010 N! = SC!: FOR J = 4 TO 0 STEP -1: DG = N! - INT(N! / 10) * 10: N! = INT(N! / 10)
7020 DX = 4 + J * 11: DY = 2: DC = 15: GOSUB 7100: NEXT
7030 LINE (140, 2)-(141, 14), 11, BF: LINE (140, 13)-(146, 14), 11, BF
7040 DG = LV MOD 10: DX = 150: DC = 11: GOSUB 7100
7050 LINE (220, 0)-(319, 15), 0, BF
7060 FOR J = 1 TO LI - 1: X = 316 - J * 16: LINE (X + 3, 6)-(X + 12, 13), 6, BF: LINE (X + 6, 3)-(X + 9, 6), 14, BF: NEXT
7070 RETURN
7100 REM a digit DG in seven segments at DX, DY, color DC
7110 LINE (DX, DY)-(DX + 7, DY + 12), 0, BF: S = SG(DG)
7120 IF S AND 1 THEN LINE (DX + 1, DY)-(DX + 6, DY + 1), DC, BF
7130 IF S AND 2 THEN LINE (DX + 6, DY + 1)-(DX + 7, DY + 6), DC, BF
7140 IF S AND 4 THEN LINE (DX + 6, DY + 6)-(DX + 7, DY + 11), DC, BF
7150 IF S AND 8 THEN LINE (DX + 1, DY + 11)-(DX + 6, DY + 12), DC, BF
7160 IF S AND 16 THEN LINE (DX, DY + 6)-(DX + 1, DY + 11), DC, BF
7170 IF S AND 32 THEN LINE (DX, DY + 1)-(DX + 1, DY + 6), DC, BF
7180 IF S AND 64 THEN LINE (DX + 1, DY + 5)-(DX + 6, DY + 6), DC, BF
7190 RETURN
8500 REM ---- speeds of the level: 12% faster each time
8510 F! = 1 + (LV - 1) * .12: FOR L = 0 TO 7: LS!(L) = LB!(L) * F!: NEXT
8520 TV! = 260 * F!: RETURN
9000 REM row types: 0 status, 1 burrows, 2 meadow, 3 road, 4 railway, 5 pavement
9010 DATA 0, 1, 2, 3, 3, 3, 2, 4, 2, 3, 3, 3, 3, 3, 5
9020 REM lanes: row, direction, speed (pixels/s), vehicles, length, color
9030 DATA 13, -1, 40, 3, 24, 12, 12, 1, 55, 2, 44, 15, 11, -1, 70, 3, 24, 14
9040 DATA 10, 1, 45, 3, 24, 9, 9, -1, 90, 2, 24, 13
9050 DATA 5, 1, 80, 2, 32, 3, 4, -1, 60, 3, 24, 5, 3, 1, 110, 2, 24, 4
9060 REM segments of the digits 0 to 9
9070 DATA 63, 6, 91, 79, 102, 109, 125, 7, 127, 111
