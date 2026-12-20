/* FUN_61106458 @ 0x61106458 */

undefined4 FUN_61106458(int param_1)

{
  undefined2 uVar1;
  char cVar2;
  byte bVar3;
  undefined1 uVar4;
  undefined4 uVar5;
  undefined4 *puVar6;
  ushort uVar7;
  undefined1 *puVar8;
  int iVar9;
  byte bVar10;
  int iVar11;
  int iVar12;
  
  if (param_1 == 0) {
LAB_61106588:
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  iVar9 = *DAT_61106698;
  if (*(int *)(iVar9 + 4) == 0) {
    iVar11 = (uint)*(byte *)(param_1 + 0xb) * 7;
    iVar12 = iVar11 + 0x12;
    if ((iVar11 + 0x10U < 0xfe) &&
       (puVar6 = (undefined4 *)FUN_611060d6(2,0,iVar12,1), puVar6 != (undefined4 *)0x0)) {
      *(undefined1 *)(puVar6 + 3) = 9;
      *(char *)((int)puVar6 + 0xe) = (char)iVar12;
      *(undefined1 *)(puVar6 + 4) = 1;
      *(undefined1 *)((int)puVar6 + 0x11) = 1;
      *(undefined1 *)((int)puVar6 + 0x15) = 9;
      *(undefined1 *)((int)puVar6 + 0xd) = 2;
      *(char *)((int)puVar6 + 0xf) = (char)((uint)iVar12 >> 8);
      *(undefined1 *)((int)puVar6 + 0x12) = 0;
      *(undefined1 *)((int)puVar6 + 0x13) = 0xc0;
      *(undefined1 *)(puVar6 + 5) = 0;
      *(undefined1 *)((int)puVar6 + 0x16) = 4;
      *(undefined1 *)((int)puVar6 + 0x17) = 0;
      *(undefined1 *)(puVar6 + 6) = 0;
      *(undefined1 *)((int)puVar6 + 0x19) = *(undefined1 *)(param_1 + 0xb);
      *(undefined1 *)((int)puVar6 + 0x1a) = *(undefined1 *)(param_1 + 8);
      *(undefined1 *)((int)puVar6 + 0x1b) = *(undefined1 *)(param_1 + 9);
      *(undefined1 *)(puVar6 + 7) = *(undefined1 *)(param_1 + 10);
      uVar4 = FUN_61106174(iVar9,*(undefined4 *)(param_1 + 0xc));
      puVar8 = (undefined1 *)((int)puVar6 + 0x1e);
      *(undefined1 *)((int)puVar6 + 0x1d) = uVar4;
      for (uVar7 = 0; uVar7 < *(byte *)(param_1 + 0xb); uVar7 = uVar7 + 1 & 0xff) {
        iVar11 = *(int *)(*(int *)(param_1 + 0x14) + (short)uVar7 * 4);
        *puVar8 = 7;
        puVar8[1] = 5;
        cVar2 = *(char *)(iVar11 + 6);
        bVar3 = *(byte *)(iVar11 + 4);
        puVar8[3] = 2;
        if (cVar2 == '\0') {
          bVar10 = 0;
        }
        else {
          bVar10 = 0x80;
        }
        puVar8[2] = bVar10 | bVar3;
        puVar8[4] = (char)*(undefined2 *)(iVar11 + 8);
        uVar1 = *(undefined2 *)(iVar11 + 8);
        puVar8[6] = 0;
        puVar8[5] = (char)((ushort)uVar1 >> 8);
        puVar8 = puVar8 + 7;
      }
      *puVar6 = *(undefined4 *)(iVar9 + 8);
      *(undefined4 **)(iVar9 + 8) = puVar6;
    }
    iVar9 = *DAT_61106698;
    if (iVar9 == 0) goto LAB_61106588;
    iVar11 = (uint)*(byte *)(param_1 + 0xb) * 0xd;
    iVar12 = iVar11 + 0x12;
    if ((iVar11 + 0x10U < 0xfe) &&
       (puVar6 = (undefined4 *)FUN_611060d6(2,0,iVar12,2), puVar6 != (undefined4 *)0x0)) {
      *(char *)((int)puVar6 + 0xe) = (char)iVar12;
      *(undefined1 *)(puVar6 + 3) = 9;
      *(char *)((int)puVar6 + 0xf) = (char)((uint)iVar12 >> 8);
      *(undefined1 *)(puVar6 + 4) = 1;
      *(undefined1 *)((int)puVar6 + 0x11) = 1;
      *(undefined1 *)((int)puVar6 + 0x15) = 9;
      *(undefined1 *)((int)puVar6 + 0x13) = 0xc0;
      *(undefined1 *)((int)puVar6 + 0xd) = 2;
      *(undefined1 *)((int)puVar6 + 0x12) = 0;
      *(undefined1 *)(puVar6 + 5) = 0;
      *(undefined1 *)((int)puVar6 + 0x16) = 4;
      *(undefined1 *)((int)puVar6 + 0x17) = 0;
      *(undefined1 *)(puVar6 + 6) = 0;
      *(undefined1 *)((int)puVar6 + 0x19) = *(undefined1 *)(param_1 + 0xb);
      *(undefined1 *)((int)puVar6 + 0x1a) = *(undefined1 *)(param_1 + 8);
      *(undefined1 *)((int)puVar6 + 0x1b) = *(undefined1 *)(param_1 + 9);
      *(undefined1 *)(puVar6 + 7) = *(undefined1 *)(param_1 + 10);
      uVar4 = FUN_61106174(iVar9,*(undefined4 *)(param_1 + 0xc));
      *(undefined1 *)((int)puVar6 + 0x1d) = uVar4;
      puVar8 = (undefined1 *)((int)puVar6 + 0x1e);
      for (uVar7 = 0; uVar7 < *(byte *)(param_1 + 0xb); uVar7 = uVar7 + 1 & 0xff) {
        iVar11 = *(int *)(*(int *)(param_1 + 0x14) + (short)uVar7 * 4);
        *puVar8 = 7;
        puVar8[1] = 5;
        cVar2 = *(char *)(iVar11 + 6);
        bVar3 = *(byte *)(iVar11 + 4);
        puVar8[3] = 2;
        if (cVar2 == '\0') {
          bVar10 = 0;
        }
        else {
          bVar10 = 0x80;
        }
        puVar8[2] = bVar10 | bVar3;
        puVar8[4] = (char)*(undefined2 *)(iVar11 + 8);
        uVar1 = *(undefined2 *)(iVar11 + 8);
        puVar8[6] = 0;
        puVar8[5] = (char)((ushort)uVar1 >> 8);
        iVar11 = *(int *)(*(int *)(param_1 + 0x14) + (short)uVar7 * 4);
        puVar8[7] = 6;
        puVar8[8] = 0x30;
        uVar5 = *(undefined4 *)(iVar11 + 0xc);
        puVar8[10] = 0;
        puVar8[9] = (char)uVar5;
        puVar8[0xb] = 0;
        puVar8[0xc] = 0;
        puVar8 = puVar8 + 0xd;
      }
      *puVar6 = *(undefined4 *)(iVar9 + 8);
      *(undefined4 **)(iVar9 + 8) = puVar6;
    }
    uVar5 = 0;
    *(int *)(*DAT_61106698 + 4) = param_1;
  }
  else {
    FUN_611070e8(0xffffffff,DAT_6110669c);
    uVar5 = 0xffffffff;
  }
  return uVar5;
}

