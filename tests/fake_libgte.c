/* "libgte falsa" em C puro, compilada para MIPS, para testar a ferramenta dwverify. */
typedef short s16; typedef unsigned int u32;
typedef struct { s16 m[3][3]; int t[3]; } MATRIX;
typedef struct { int vx, vy, vz, pad; } VECTOR;
typedef struct { s16 vx, vy, vz, pad; } SVECTOR;
long SquareRoot0(long a)
{
    unsigned long x = (unsigned long)a, r = 0, bit = 1UL << 30;
    while (bit > x) bit >>= 2;
    while (bit) { if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; }
    return (long)r;
}
MATRIX *TransMatrix(MATRIX *m, VECTOR *v) { m->t[0] = v->vx; m->t[1] = v->vy; m->t[2] = v->vz; return m; }
MATRIX *ScaleMatrix(MATRIX *m, VECTOR *v)
{
    int i;
    for (i = 0; i < 3; i++) {
        m->m[i][0] = (s16)((m->m[i][0] * v->vx) >> 12);
        m->m[i][1] = (s16)((m->m[i][1] * v->vy) >> 12);
        m->m[i][2] = (s16)((m->m[i][2] * v->vz) >> 12);
    }
    return m;
}
MATRIX *TransposeMatrix(MATRIX *m0, MATRIX *m1)
{
    s16 t[3][3]; int i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t[i][j] = m0->m[j][i];
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) m1->m[i][j] = t[i][j];
    return m1;
}
VECTOR *ApplyMatrixLV(MATRIX *m, VECTOR *v0, VECTOR *v1)
{
    long long x = v0->vx, y = v0->vy, z = v0->vz;
    int ox = (int)((m->m[0][0] * x + m->m[0][1] * y + m->m[0][2] * z) >> 12);
    int oy = (int)((m->m[1][0] * x + m->m[1][1] * y + m->m[1][2] * z) >> 12);
    int oz = (int)((m->m[2][0] * x + m->m[2][1] * y + m->m[2][2] * z) >> 12);
    v1->vx = ox; v1->vy = oy; v1->vz = oz;
    return v1;
}
