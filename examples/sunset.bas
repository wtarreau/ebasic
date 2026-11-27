10 REM SUNSET - a picture for a 320x240 graphics screen (256 colors)
20 REM on Unix: ebasic -o sunset.png examples/sunset.bas </dev/null
30 SCREEN 1: CLS
40 REM sky: colors 100-139 from dark blue to orange
50 FOR I = 0 TO 39
60 R = 20 + I * 6: G = 10 + I * 3: B = 120 - I * 3
70 PALETTE 100 + I, R * 65536 + G * 256 + B
80 LINE (0, I * 4)-(319, I * 4 + 3), 100 + I, BF
90 NEXT
100 REM the sun, half set
110 CIRCLE (160, 160), 36, 14: PAINT (160, 150), 14, 14
120 REM sea: colors 140-159, with reflections
130 FOR I = 0 TO 19
140 PALETTE 140 + I, (60 - I * 3) * 65536 + (40 - I) * 256 + 90 + I * 4
150 LINE (0, 160 + I * 4)-(319, 163 + I * 4), 140 + I, BF
160 W = 30 - I: IF W > 0 THEN LINE (160 - W, 162 + I * 4)-(160 + W, 162 + I * 4), 14
170 NEXT
180 REM mountains
190 PSET (0, 160): DRAW "C16 M40,120 M70,140 M110,100 M140,160 M0,160"
200 PSET (180, 160): DRAW "C16 M220,110 M250,130 M290,90 M319,160 M180,160"
210 PAINT (40, 150), 16, 16: PAINT (110, 140), 16, 16: PAINT (290, 140), 16, 16
220 REM birds
230 FOR I = 1 TO 4: X = 60 + I * 37: Y = 40 + (I MOD 2) * 12
240 PSET (X - 5, Y - 2), 0: DRAW "C0 F2 E2 E2 F2": NEXT
