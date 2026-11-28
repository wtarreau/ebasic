10 REM MOUSE MAZE - the mouse eats every seed of the hedge maze while
20 REM three cats chase it. A cheese wedge scares them for a while: the
30 REM mouse then sends any cat it catches back to its basket. 320x240,
40 REM 16 colors. Arrows (W A S D) steer, Space or P pause, Esc or Q quit.
50 REM On Unix (screen saved at exit): ebasic -L -g 320x240 -o m.png maze
60 DEFINT A-Z: RANDOMIZE TIMER
70 DIM M(19, 13), MZ$(13), EX(3), EY(3), SG(9)
80 DIM CX(2), CY(2), CD(2), CC(2), CH(2), CT!(2), CW!(2)
90 FOR I = 0 TO 13: READ MZ$(I): NEXT
100 FOR I = 0 TO 3: READ EX(I), EY(I): NEXT
110 FOR I = 0 TO 9: READ SG(I): NEXT
120 FOR I = 0 TO 2: READ CC(I): NEXT
130 REM the text on the display too, where CONSOLE exists (boards with one)
140 ON ERROR GOTO 160: C1 = CONSOLE: IF C1 = 0 THEN CONSOLE "LCD"
150 ON ERROR GOTO 0: GOTO 170
160 C1 = -1: RESUME 150
170 PRINT CHR$(27); "[?25l";: HI! = 0
200 REM ---- title
210 SC! = 0: LI = 3: LV = 1: GOSUB 2000: GOSUB 7000
220 LINE (24, 56)-(295, 151), 0, BF: LINE (26, 58)-(293, 149), 14, B
230 COLOR 14, 0: LOCATE 9, 15: PRINT " MOUSE MAZE ";
240 COLOR 15, 0: LOCATE 11, 6: PRINT "Eat all the seeds, avoid cats.";
250 LOCATE 12, 6: PRINT "Cheese makes them flee.";
260 LOCATE 14, 6: PRINT "Arrows steer, Space pauses,";
265 LOCATE 15, 6: PRINT "Esc quits.";
270 COLOR 10, 0: LOCATE 17, 10: PRINT " Press Enter to start ";
280 K$ = INKEY$: IF K$ = "" THEN SLEEP .05: GOTO 280
290 IF K$ = CHR$(27) OR K$ = "q" OR K$ = "Q" THEN 990
300 IF K$ <> CHR$(13) AND K$ <> " " THEN 280
400 REM ---- new game, new level
410 SC! = 0: LI = 3: LV = 1
420 GOSUB 2000: GOSUB 7000: GOSUB 3000
500 REM ---- the main loop: the mouse and each cat move at their own pace
510 T! = TIMER - T0!
520 IF T! >= MT! THEN GOSUB 4000: MT! = MT! + MS!: IF MT! < T! THEN MT! = T! + MS!
530 IF DE THEN GOSUB 6500: IF LI = 0 THEN 900
540 IF NS = 0 THEN GOSUB 6800
550 FOR I = 0 TO 2: IF T! >= CT!(I) THEN GOSUB 5000
560 NEXT
570 IF DE THEN GOSUB 6500: IF LI = 0 THEN 900
580 IF SE! > 0 AND T! >= SE! THEN GOSUB 4800
590 K$ = INKEY$: IF K$ <> "" THEN GOSUB 600: IF QU THEN 990
595 SLEEP .01: GOTO 510
600 REM ---- a key: arrows give CHR$(0) + H, P, K or M
610 IF LEN(K$) = 2 THEN K = INSTR("HMPK", RIGHT$(K$, 1)) ELSE K = INSTR("WDSAwdsa", K$): IF K > 4 THEN K = K - 4
620 IF K$ = CHR$(27) OR K$ = "q" OR K$ = "Q" THEN QU = 1: RETURN
630 IF K$ = " " OR K$ = "p" OR K$ = "P" THEN GOSUB 6900: RETURN
640 IF K THEN ND = K - 1
650 RETURN
900 REM ---- game over
910 IF SC! > HI! THEN HI! = SC!
920 COLOR 15, 4: LOCATE 13, 15: PRINT " GAME  OVER ";
930 COLOR 14, 0: LOCATE 15, 13: PRINT " Best:"; HI!; " ";
940 SLEEP 1: K$ = INKEY$: WHILE K$ <> "": K$ = INKEY$: WEND
950 K$ = INKEY$: IF K$ = "" THEN SLEEP .05: GOTO 950
960 IF K$ = CHR$(27) OR K$ = "q" OR K$ = "Q" THEN 990
970 GOTO 400
990 COLOR 7, 0: CLS: PRINT CHR$(27); "[?25h";: IF C1 = 0 THEN CONSOLE "SERIAL"
995 END
2000 REM ---- the maze: cells 0 floor, 1 hedge, 2 seed, 3 cheese, 4 basket, 5 door
2010 COLOR 7, 0: CLS: NS = 0
2020 FOR R = 0 TO 13: FOR C = 0 TO 19
2030 V = INSTR(" #.oB-", MID$(MZ$(R), C + 1, 1)) - 1: M(C, R) = V: IF V = 2 OR V = 3 THEN NS = NS + 1
2040 X = C * 16: Y = R * 16 + 16: IF V = 1 THEN LINE (X, Y)-(X + 15, Y + 15), 2, BF ELSE GOSUB 3100
2050 NEXT C, R
2060 REM the hedges get a light edge where they meet a path
2070 FOR R = 0 TO 13: FOR C = 0 TO 19: IF M(C, R) = 1 THEN GOSUB 2080
2075 NEXT C, R: RETURN
2080 REM a hedge cell C, R with its light edges
2085 X = C * 16: Y = R * 16 + 16: LINE (X, Y)-(X + 15, Y + 15), 2, BF
2090 IF R > 0 THEN IF M(C, R - 1) <> 1 THEN LINE (X, Y)-(X + 15, Y), 10
2100 IF R < 13 THEN IF M(C, R + 1) <> 1 THEN LINE (X, Y + 15)-(X + 15, Y + 15), 10
2110 IF C > 0 THEN IF M(C - 1, R) <> 1 THEN LINE (X, Y)-(X, Y + 15), 10
2115 IF C < 19 THEN IF M(C + 1, R) <> 1 THEN LINE (X + 15, Y)-(X + 15, Y + 15), 10
2120 RETURN
3000 REM ---- the mouse and the cats at their start
3010 MX = 9: MY = 12: MD = 3: ND = 3: DE = 0: SE! = 0: IF M(MX, MY) = 2 THEN M(MX, MY) = 0: NS = NS - 1
3020 X = MX * 16: Y = MY * 16 + 16: GOSUB 3200
3030 F! = 1 + (LV - 1) * .1: MS! = .16 / F!: CS! = .2 / F!
3040 T0! = TIMER: MT! = .5
3050 FOR I = 0 TO 2: CH(I) = 0: CX(I) = 8 + I: CY(I) = 9: CW!(I) = 1 + I * 3 / F!: CT!(I) = CW!(I)
3060 X = CX(I) * 16: Y = CY(I) * 16 + 16: C = CC(I): GOSUB 3300: NEXT
3070 RETURN
3100 REM a path cell at X, Y and its content V
3110 IF V = 4 THEN LINE (X, Y)-(X + 15, Y + 15), 6, BF: RETURN
3120 LINE (X, Y)-(X + 15, Y + 15), 0, BF
3130 IF V = 2 THEN LINE (X + 7, Y + 7)-(X + 8, Y + 8), 14, BF
3140 IF V = 3 THEN LINE (X + 4, Y + 9)-(X + 12, Y + 12), 14, BF: LINE (X + 6, Y + 6)-(X + 12, Y + 8), 14, BF: LINE (X + 9, Y + 4)-(X + 12, Y + 5), 14, BF: PSET (X + 8, Y + 10), 6
3150 IF V = 5 THEN LINE (X, Y + 13)-(X + 15, Y + 14), 13, BF
3160 RETURN
3200 REM the mouse at X, Y
3210 LINE (X + 4, Y + 6)-(X + 11, Y + 12), 7, BF: LINE (X + 5, Y + 13)-(X + 10, Y + 13), 7
3220 LINE (X + 2, Y + 2)-(X + 5, Y + 5), 13, BF: LINE (X + 10, Y + 2)-(X + 13, Y + 5), 13, BF
3230 PSET (X + 6, Y + 8), 0: PSET (X + 9, Y + 8), 0: PSET (X + 7, Y + 10), 12: PSET (X + 8, Y + 10), 12
3240 LINE (X + 11, Y + 13)-(X + 14, Y + 15), 7: RETURN
3300 REM a cat at X, Y, color C (white when scared)
3310 IF SE! > 0 THEN C = 15
3320 LINE (X + 2, Y + 5)-(X + 13, Y + 14), C, BF
3330 LINE (X + 2, Y + 1)-(X + 4, Y + 4), C, BF: LINE (X + 11, Y + 1)-(X + 13, Y + 4), C, BF
3340 IF SE! > 0 THEN E = 9 ELSE E = 14
3350 LINE (X + 4, Y + 7)-(X + 6, Y + 9), E, BF: LINE (X + 9, Y + 7)-(X + 11, Y + 9), E, BF
3360 PSET (X + 5, Y + 8), 0: PSET (X + 10, Y + 8), 0: LINE (X + 7, Y + 11)-(X + 8, Y + 11), 0
3370 RETURN
4000 REM ---- the mouse moves one cell: the wanted way if open, else on
4010 D = ND: GOSUB 4500: IF OK THEN MD = ND ELSE D = MD: GOSUB 4500: IF OK = 0 THEN RETURN
4020 X = MX * 16: Y = MY * 16 + 16: V = M(MX, MY): GOSUB 3100
4030 MX = NX: MY = NY: V = M(MX, MY)
4040 IF V = 2 THEN M(MX, MY) = 0: NS = NS - 1: SC! = SC! + 10: GOSUB 7000
4050 IF V = 3 THEN M(MX, MY) = 0: NS = NS - 1: SC! = SC! + 50: GOSUB 7000: GOSUB 4700
4060 X = MX * 16: Y = MY * 16 + 16: GOSUB 3200
4070 FOR J = 0 TO 2: IF CH(J) AND CX(J) = MX AND CY(J) = MY THEN CK = J: GOSUB 6000
4080 NEXT: RETURN
4500 REM can the mouse go way D? NX, NY: the cell there
4510 NX = MX + EX(D): NY = MY + EY(D): IF NX < 0 THEN NX = 19 ELSE IF NX > 19 THEN NX = 0
4520 V = M(NX, NY): OK = V = 0 OR V = 2 OR V = 3: RETURN
4700 REM cheese: the cats are scared, turn white and slow down
4710 SE! = T! + 7 / F!: FOR J = 0 TO 2: IF CH(J) THEN CD(J) = (CD(J) + 2) MOD 4: X = CX(J) * 16: Y = CY(J) * 16 + 16: C = CC(J): GOSUB 3300
4720 NEXT: BEEP: RETURN
4800 REM the cats are no longer scared
4810 SE! = 0: FOR J = 0 TO 2: IF CH(J) THEN X = CX(J) * 16: Y = CY(J) * 16 + 16: C = CC(J): GOSUB 3300
4820 NEXT: RETURN
5000 REM ---- cat I moves: out of the basket when its time comes, then
5010 REM toward its target at each crossing, never turning back
5020 IF CH(I) THEN 5100
5030 X = CX(I) * 16: Y = CY(I) * 16 + 16: V = 4: GOSUB 3100
5040 CH(I) = 1: CX(I) = 9 - (I = 1): CY(I) = 7: CD(I) = 1 - 2 * (RND < .5)
5050 GOTO 5300
5100 IF SE! > 0 THEN W = 4 ELSE IF I = 0 THEN TX = MX: TY = MY: W = 0 ELSE IF I = 1 THEN TX = MX + 4 * EX(MD): TY = MY + 4 * EY(MD): W = 0 ELSE TX = MX: TY = MY: W = 2
5110 BD = -1: BS = 32767: N = 0
5120 FOR D = 0 TO 3: IF D = (CD(I) + 2) MOD 4 THEN 5180
5130 NX = CX(I) + EX(D): NY = CY(I) + EY(D): IF NX < 0 THEN NX = 19 ELSE IF NX > 19 THEN NX = 0
5140 V = M(NX, NY): IF V = 1 OR V >= 4 THEN 5180
5150 N = N + 1: IF W AND RND * W < 1 THEN S = RND * 1000 ELSE S = (NX - TX) ^ 2 + (NY - TY) ^ 2
5160 IF W = 4 THEN S = RND * 1000
5170 IF S < BS THEN BS = S: BD = D
5180 NEXT
5190 IF BD < 0 THEN BD = (CD(I) + 2) MOD 4
5200 X = CX(I) * 16: Y = CY(I) * 16 + 16: V = M(CX(I), CY(I)): GOSUB 3100
5220 CD(I) = BD: CX(I) = CX(I) + EX(BD): CY(I) = CY(I) + EY(BD)
5230 IF CX(I) < 0 THEN CX(I) = 19 ELSE IF CX(I) > 19 THEN CX(I) = 0
5300 X = CX(I) * 16: Y = CY(I) * 16 + 16: C = CC(I): GOSUB 3300
5310 IF SE! > 0 THEN CT!(I) = T! + CS! * 1.7 ELSE CT!(I) = T! + CS!
5320 IF CX(I) = MX AND CY(I) = MY THEN CK = I: GOSUB 6000
5330 RETURN
6000 REM ---- cat CK and the mouse meet: caught if scared, else the end
6010 IF SE! = 0 THEN DE = 1: RETURN
6020 SC! = SC! + 100: GOSUB 7000: BEEP
6030 CH(CK) = 0: CX(CK) = 8 + CK: CY(CK) = 9: CT!(CK) = T! + 3
6040 X = CX(CK) * 16: Y = CY(CK) * 16 + 16: C = CC(CK): GOSUB 3300
6050 X = MX * 16: Y = MY * 16 + 16: GOSUB 3200: RETURN
6500 REM ---- caught by a cat: three flashes, one mouse less
6510 X = MX * 16: Y = MY * 16 + 16
6520 FOR J = 1 TO 3: LINE (X + 2, Y + 2)-(X + 13, Y + 13), 12, BF: BEEP: SLEEP .12: GOSUB 3200: SLEEP .12: NEXT
6530 V = M(MX, MY): GOSUB 3100
6540 FOR J = 0 TO 2: X = CX(J) * 16: Y = CY(J) * 16 + 16: V = M(CX(J), CY(J)): GOSUB 3100: NEXT
6550 LI = LI - 1: GOSUB 7000: IF LI THEN GOSUB 3000 ELSE DE = 0
6560 RETURN
6800 REM ---- all the seeds eaten: the next level, faster
6810 FOR J = 1 TO 3: BEEP: SLEEP .15: NEXT: SLEEP .5
6820 SC! = SC! + 500: LV = LV + 1: GOSUB 2000: GOSUB 7000: GOSUB 3000: RETURN
6900 REM ---- pause
6910 P! = TIMER: COLOR 15, 1: LOCATE 15, 17: PRINT " PAUSED ";
6920 K$ = INKEY$: IF K$ = "" THEN SLEEP .05: GOTO 6920
6930 T0! = T0! + TIMER - P!
6940 FOR R = 6 TO 7: FOR C = 7 TO 12: X = C * 16: Y = R * 16 + 16: V = M(C, R): IF V = 1 THEN GOSUB 2080 ELSE GOSUB 3100
6950 NEXT C, R
6960 X = MX * 16: Y = MY * 16 + 16: GOSUB 3200
6970 FOR J = 0 TO 2: X = CX(J) * 16: Y = CY(J) * 16 + 16: C = CC(J): GOSUB 3300: NEXT
6980 RETURN
7000 REM ---- the status line: score, level, mice left
7010 N! = SC!: FOR DI = 4 TO 0 STEP -1: DG = N! - INT(N! / 10) * 10: N! = INT(N! / 10)
7020 DX = 4 + DI * 11: DY = 2: DC = 15: GOSUB 7100: NEXT
7030 LINE (140, 2)-(141, 14), 11, BF: LINE (140, 13)-(146, 14), 11, BF
7040 DG = LV MOD 10: DX = 150: DC = 11: GOSUB 7100
7050 LINE (220, 0)-(319, 15), 0, BF
7060 FOR DI = 1 TO LI - 1: X = 316 - DI * 16: LINE (X + 4, 6)-(X + 11, 12), 7, BF: LINE (X + 3, 3)-(X + 5, 5), 13, BF: LINE (X + 10, 3)-(X + 12, 5), 13, BF: NEXT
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
9000 REM the maze, 20 x 14 cells: # hedge, . seed, o cheese, B basket, - door
9010 DATA "####################", "#........##........#"
9020 DATA "#o##.###.##.###.##o#", "#..................#"
9030 DATA "#.##.#.######.#.##.#", "#....#...##...#....#"
9040 DATA "####.###.##.###.####", "    .#........#.    "
9050 DATA "####.#.##--##.#.####", "####.#.#BBBB#.#.####"
9060 DATA "#......######......#", "#o##.#........#.##o#"
9070 DATA "#..................#", "####################"
9080 REM ways 0 up, 1 right, 2 down, 3 left
9090 DATA 0, -1, 1, 0, 0, 1, -1, 0
9100 REM segments of the digits 0 to 9
9110 DATA 63, 6, 91, 79, 102, 109, 125, 7, 127, 111
9120 REM colors of the cats
9130 DATA 12, 11, 5
