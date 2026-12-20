/* FUN_6110b6a0 @ 0x6110b6a0 */

int FUN_6110b6a0(int param_1)

{
  int iVar1;
  int iVar2;
  int *piVar3;
  int *piVar4;
  int iVar5;
  undefined4 uVar6;
  int iVar7;
  int iVar8;
  undefined4 uVar9;
  uint uVar10;
  uint uVar11;
  int iVar12;
  int *piVar13;
  int iVar14;
  int local_a8;
  uint local_a4;
  int local_30;
  
  piVar4 = (int *)FUN_6110870c(0x20,0x100);
  if (piVar4 == (int *)0x0) {
    FUN_611070e8(0xffffffff,DAT_6110b924);
    return -1;
  }
  iVar5 = FUN_611034b0(piVar4,0x100,param_1,0);
  if (iVar5 == 0) {
    if ((*piVar4 == DAT_6110b92c) && (piVar4[1] == DAT_6110b930)) {
      iVar5 = FUN_6110b5d4(piVar4);
      piVar13 = DAT_6110b94c;
      if (iVar5 == 0) {
        if (*DAT_6110b94c == 0) {
          iVar7 = FUN_61108730(*DAT_6110b938,0x40);
          *piVar13 = iVar7;
          if (iVar7 == 0) {
                    /* WARNING: Subroutine does not return */
            FUN_61107094();
          }
        }
        local_a8 = 0;
        for (local_a4 = 0; local_30 = param_1 + 0x100, iVar7 = iVar5,
            local_a4 < *DAT_6110b938 + 1U >> 1; local_a4 = local_a4 + 1) {
          iVar7 = FUN_611034b0(piVar4,0x100,local_30,0);
          if (iVar7 != 0) {
            FUN_611070e8(0xffffffff,DAT_6110b948);
            break;
          }
          iVar12 = local_a8 * 0x40;
          iVar7 = 0;
          piVar13 = piVar4;
          do {
            if (local_a8 == *DAT_6110b938) break;
            uVar10 = (uint)*(byte *)(piVar13 + 9) |
                     (uint)*(byte *)((int)piVar13 + 0x25) << 8 |
                     (uint)*(byte *)((int)piVar13 + 0x26) << 0x10 |
                     (uint)*(byte *)((int)piVar13 + 0x27) << 0x18;
            iVar1 = piVar13[10];
            iVar14 = iVar12 + iVar7;
            iVar8 = *DAT_6110b94c + iVar14;
            *(uint *)(iVar8 + 0x28) = uVar10;
            *(int *)(iVar8 + 0x2c) = iVar1;
            uVar11 = (uint)*(byte *)(piVar13 + 0xb) |
                     (uint)*(byte *)((int)piVar13 + 0x2d) << 8 |
                     (uint)*(byte *)((int)piVar13 + 0x2e) << 0x10 |
                     (uint)*(byte *)((int)piVar13 + 0x2f) << 0x18;
            iVar2 = piVar13[0xc];
            *(uint *)(iVar8 + 0x30) = uVar11;
            *(int *)(iVar8 + 0x34) = iVar2;
            piVar3 = DAT_6110b94c;
            *(uint *)(iVar8 + 0x38) = (uVar11 + 1) - uVar10;
            *(uint *)(iVar8 + 0x3c) =
                 ((iVar2 + (uint)(0xfffffffe < uVar11)) - iVar1) - (uint)(uVar11 + 1 < uVar10);
            FUN_61108834(iVar8,0,0x24);
            FUN_611087a6(*piVar3 + iVar14,piVar13,0x24);
            iVar7 = iVar7 + 0x40;
            local_a8 = local_a8 + 1;
            piVar13 = piVar13 + 0x20;
          } while (iVar7 != 0x80);
          param_1 = local_30;
        }
        goto LAB_6110b916;
      }
    }
    else {
      iVar5 = 1;
    }
    uVar6 = 1;
    uVar9 = DAT_6110b934;
  }
  else {
    uVar6 = 0xffffffff;
    uVar9 = DAT_6110b928;
  }
  FUN_611070e8(uVar6,uVar9);
  iVar7 = iVar5;
LAB_6110b916:
  thunk_FUN_6110c008(piVar4);
  return iVar7;
}

