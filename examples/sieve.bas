10 REM Sieve of Eratosthenes
20 N = 1000: DIM F%(N)
30 C = 0
40 FOR I = 2 TO N
50   IF F%(I) THEN 90
60   C = C + 1: IF C <= 20 THEN PRINT I;
70   FOR J = I * I TO N STEP I: F%(J) = -1: NEXT J
90 NEXT I
100 PRINT: PRINT C; "primes below"; N
