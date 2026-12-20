/* FUN_61100524 @ 0x61100524 */

undefined4 FUN_61100524(short *param_1,undefined4 param_2)

{
  ushort uVar1;
  int *piVar2;
  undefined4 uVar3;
  int iVar4;
  short sVar5;
  short *psVar6;
  int iVar7;
  
  if (*param_1 == -0x33ab) {
    FUN_611070e8(1,DAT_61100600,*(undefined1 *)((int)param_1 + 3),(char)param_1[1]);
    uVar3 = DAT_6110060c;
    piVar2 = DAT_61100608;
    if (*(int *)(param_1 + 2) - 5U == ~*(uint *)(param_1 + 4)) {
      uVar1 = param_1[6];
      *DAT_61100608 = *(int *)(param_1 + 2) + -6;
      FUN_611070e8(1,uVar3);
      iVar7 = 0;
      psVar6 = param_1 + 0x14;
      do {
        if (*piVar2 <= iVar7) {
          return 0;
        }
        iVar4 = FUN_6110b248(*(undefined4 *)(psVar6 + -8),*(undefined4 *)(psVar6 + -8),DAT_61100610)
        ;
        sVar5 = psVar6[-10];
        if (iVar4 == 0) {
LAB_611005b0:
          FUN_611070e8(1,DAT_61100614,sVar5);
          if ((int)((uint)*(byte *)(psVar6 + -9) << 0x1f) < 0) {
            FUN_611002fc(psVar6 + -10,param_2,(uint)uVar1 + (int)param_1);
          }
        }
        else {
          if (sVar5 == 0x4a40) {
            sVar5 = 0x4a40;
            goto LAB_611005b0;
          }
          FUN_611070e8(0xffffffff,DAT_61100618,*(undefined4 *)(psVar6 + -8));
        }
        FUN_611070e8(1,DAT_6110061c,iVar7);
        iVar7 = iVar7 + 1;
        psVar6 = psVar6 + 10;
      } while( true );
    }
    FUN_611070e8(0xffffffff,DAT_61100604);
  }
  else {
    FUN_611070e8(0xffffffff,DAT_611005fc);
  }
  FUN_611070e8(0xffffffff,DAT_61100620);
  return 0xffffffff;
}

