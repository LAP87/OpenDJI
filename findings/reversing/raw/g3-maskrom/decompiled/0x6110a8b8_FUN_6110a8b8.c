/* FUN_6110a8b8 @ 0x6110a8b8 */

void FUN_6110a8b8(int param_1,undefined1 *param_2,uint param_3)

{
  int *piVar1;
  int *piVar2;
  uint uVar3;
  undefined1 *puVar4;
  uint uVar5;
  int iVar6;
  uint uVar7;
  int iVar8;
  uint *puVar9;
  uint uVar10;
  uint uVar11;
  uint uVar12;
  int iVar13;
  uint uVar14;
  uint uVar15;
  uint uVar16;
  uint local_138;
  uint local_134;
  uint local_128 [65];
  
  uVar11 = *(uint *)(param_1 + 8);
  *(uint *)(param_1 + 8) = uVar11 + param_3;
  *(uint *)(param_1 + 0xc) =
       *(int *)(param_1 + 0xc) + ((int)param_3 >> 0x1f) + (uint)CARRY4(uVar11,param_3);
  puVar4 = param_2;
  uVar11 = uVar11 & 0x3f;
  while (puVar4 != param_2 + param_3) {
    uVar5 = uVar11 + 1;
    *(undefined1 *)(uVar11 + param_1 + 0x10) = *puVar4;
    if (uVar5 == 0x40) {
      iVar13 = 0;
      do {
        iVar6 = param_1 + 0x10 + iVar13;
        iVar8 = iVar13 + 4;
        *(uint *)((int)local_128 + iVar13) =
             (uint)*(byte *)(iVar6 + 3) | (uint)*(byte *)(param_1 + 0x10 + iVar13) << 0x18 |
             (uint)*(byte *)(iVar6 + 1) << 0x10 | (uint)*(byte *)(iVar6 + 2) << 8;
        iVar13 = iVar8;
      } while (iVar8 != 0x40);
      puVar9 = local_128;
      iVar13 = 0;
      do {
        uVar5 = puVar9[1];
        piVar1 = (int *)((int)local_128 + iVar13);
        uVar11 = puVar9[0xe];
        iVar13 = iVar13 + 4;
        puVar9[0x10] = ((uVar11 >> 0x11 | uVar11 << 0xf) ^ (uVar11 >> 0x13 | uVar11 << 0xd) ^
                       uVar11 >> 10) +
                       *piVar1 + puVar9[9] +
                       ((uVar5 >> 7 | uVar5 << 0x19) ^ (uVar5 >> 0x12 | uVar5 << 0xe) ^ uVar5 >> 3);
        puVar9 = puVar9 + 1;
      } while (iVar13 != 0xc0);
      iVar13 = 0;
      uVar11 = *(uint *)(param_1 + 0x50);
      uVar5 = *(uint *)(param_1 + 0x60);
      uVar3 = *(uint *)(param_1 + 0x58);
      uVar14 = *(uint *)(param_1 + 0x54);
      uVar10 = *(uint *)(param_1 + 100);
      uVar15 = *(uint *)(param_1 + 0x68);
      local_138 = *(uint *)(param_1 + 0x6c);
      local_134 = *(uint *)(param_1 + 0x5c);
      while( true ) {
        uVar16 = uVar15;
        uVar15 = uVar10;
        uVar12 = uVar3;
        uVar10 = uVar5;
        uVar7 = uVar11;
        piVar2 = (int *)((int)local_128 + iVar13);
        piVar1 = (int *)(iVar13 + DAT_6110aa40);
        iVar13 = iVar13 + 4;
        iVar6 = (uVar16 & ~uVar10 ^ uVar15 & uVar10) +
                *piVar1 + *piVar2 +
                ((uVar10 >> 6 | uVar10 << 0x1a) ^ (uVar10 >> 0xb | uVar10 << 0x15) ^
                (uVar10 >> 0x19 | uVar10 << 7)) + local_138;
        uVar5 = local_134 + iVar6;
        uVar11 = ((uVar12 ^ uVar14) & uVar7 ^ uVar12 & uVar14) +
                 ((uVar7 >> 2 | uVar7 << 0x1e) ^ (uVar7 >> 0xd | uVar7 << 0x13) ^
                 (uVar7 >> 0x16 | uVar7 << 10)) + iVar6;
        if (iVar13 == 0x100) break;
        uVar3 = uVar14;
        uVar14 = uVar7;
        local_138 = uVar16;
        local_134 = uVar12;
      }
      *(uint *)(param_1 + 0x54) = uVar7 + *(uint *)(param_1 + 0x54);
      *(uint *)(param_1 + 0x5c) = uVar12 + *(uint *)(param_1 + 0x5c);
      *(uint *)(param_1 + 100) = uVar10 + *(uint *)(param_1 + 100);
      *(uint *)(param_1 + 0x50) = *(uint *)(param_1 + 0x50) + uVar11;
      *(uint *)(param_1 + 0x68) = *(uint *)(param_1 + 0x68) + uVar15;
      *(uint *)(param_1 + 0x60) = *(uint *)(param_1 + 0x60) + uVar5;
      *(uint *)(param_1 + 0x58) = uVar14 + *(uint *)(param_1 + 0x58);
      *(uint *)(param_1 + 0x6c) = *(uint *)(param_1 + 0x6c) + uVar16;
      uVar5 = 0;
    }
    puVar4 = puVar4 + 1;
    uVar11 = uVar5;
  }
  return;
}

