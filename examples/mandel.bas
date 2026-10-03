10 REM ASCII Mandelbrot set
20 FOR Y = -12 TO 12
30   L$ = ""
40   FOR X = -39 TO 39
50     CA = X * .0458: CB = Y * .08333
60     A = CA: B = CB
70     FOR I = 0 TO 15
80       T = A * A - B * B + CA
90       B = 2 * A * B + CB: A = T
100      IF A * A + B * B > 4 THEN 130
110    NEXT I
120    L$ = L$ + " ": GOTO 140
130    L$ = L$ + MID$(".,-~:;=!*#$@%&+X", I + 1, 1)
140  NEXT X
150  PRINT L$
160 NEXT Y
