/* FUN_61101c7c @ 0x61101c7c */

/* WARNING: Control flow encountered bad instruction data */

void FUN_61101c7c(void)

{
  char cVar1;
  int *piVar2;
  undefined4 uVar3;
  uint *puVar4;
  int iVar5;
  uint uVar6;
  undefined1 *unaff_r4;
  int iVar7;
  undefined4 unaff_r5;
  uint uVar8;
  undefined4 unaff_r6;
  int iVar9;
  undefined4 unaff_r7;
  undefined4 unaff_r8;
  uint uVar10;
  undefined4 unaff_r9;
  undefined4 unaff_r10;
  undefined4 unaff_r11;
  undefined4 unaff_lr;
  undefined1 auStack_24 [4];
  
  piVar2 = DAT_61101d04;
  puVar4 = DAT_61101d00;
  uVar10 = *DAT_61101d00;
  iVar9 = *DAT_61101d04;
  uVar6 = uVar10;
  do {
    if (uVar6 == 0) {
      iVar5 = DAT_61101d0c;
LAB_61101cd8:
      *(undefined4 *)(iVar5 + 0x18) = 2;
      if (iVar5 == iVar9) {
        return;
      }
      iVar7 = *(int *)(iVar5 + 0x1c);
      *piVar2 = iVar5;
      if (iVar7 < 1) {
        *(undefined4 *)(iVar5 + 0x1c) = 1;
      }
      piVar2 = DAT_61100f44;
      iVar7 = *DAT_61100f44;
      if (iVar7 != 0) {
        *(undefined1 *)(iVar9 + 0x30) = 1;
        *piVar2 = 0;
        cVar1 = *(char *)(iVar5 + 0x30);
        *(int *)(iVar9 + 0x2c) = iVar7;
        uVar3 = DAT_61100f48;
        iVar9 = *(int *)(iVar5 + 0x2c);
        if (cVar1 == '\0') {
          *(undefined4 *)(iVar9 + -0xc) = 0;
          *(undefined4 *)(iVar9 + -8) = uVar3;
          *(undefined4 *)(iVar9 + -0x10) = 0;
          *(undefined4 *)(iVar9 + -0x14) = 0;
          *(undefined4 *)(iVar9 + -0x18) = 0;
          *(undefined4 *)(iVar9 + -0x1c) = 0;
          *(undefined4 *)(iVar9 + -4) = 0x1000000;
          *(undefined4 *)(iVar9 + -0x20) = 0;
          ClearExclusiveLocal();
                    /* WARNING: Bad instruction - Truncating control flow here */
          halt_baddata();
        }
        enableIRQinterrupts();
        ClearExclusiveLocal();
        return;
      }
      *(undefined1 *)(iVar9 + 0x30) = 0;
      if (*(char *)(iVar5 + 0x30) != '\0') {
        *(undefined1 **)(iVar9 + 0x2c) = auStack_24;
        unaff_r4 = *(undefined1 **)(iVar5 + 0x2c);
        ClearExclusiveLocal();
        enableIRQinterrupts();
        software_interrupt(0);
        register0x00000054 = (BADSPACEBASE *)unaff_r4;
      }
      *(undefined4 *)((int)register0x00000054 + -4) = unaff_lr;
      *(undefined4 *)((int)register0x00000054 + -8) = unaff_r11;
      *(undefined4 *)((int)register0x00000054 + -0xc) = unaff_r10;
      *(undefined4 *)((int)register0x00000054 + -0x10) = unaff_r9;
      *(undefined4 *)((int)register0x00000054 + -0x14) = unaff_r8;
      *(undefined4 *)((int)register0x00000054 + -0x18) = unaff_r7;
      *(undefined4 *)((int)register0x00000054 + -0x1c) = unaff_r6;
      *(undefined4 *)((int)register0x00000054 + -0x20) = unaff_r5;
      *(undefined1 **)((int)register0x00000054 + -0x24) = unaff_r4;
      *(undefined1 **)(iVar9 + 0x2c) = (undefined1 *)((int)register0x00000054 + -0x24);
      ClearExclusiveLocal();
      return;
    }
    uVar8 = 0x1f - LZCOUNT(uVar6);
    iVar7 = DAT_61101d08 + uVar8 * 8;
    iVar5 = *(int *)(iVar7 + 4);
    if (iVar5 != iVar7) {
      FUN_61101c30(iVar5);
      if (*(int *)(iVar7 + 4) == iVar7) {
        *puVar4 = uVar10 & ~(1 << (uVar8 & 0xff));
      }
      iVar5 = iVar5 + -0xc;
      goto LAB_61101cd8;
    }
    uVar6 = uVar6 & ~(1 << (uVar8 & 0xff));
  } while( true );
}

