/* FUN_611076fc @ 0x611076fc */

void FUN_611076fc(void)

{
  int *piVar1;
  int iVar2;
  int iVar3;
  undefined4 uVar4;
  int iVar5;
  int iVar6;
  int *piVar7;
  
  piVar1 = DAT_611077e8;
  do {
    FUN_61101a6c(DAT_611077ec,0xffffffff);
    FUN_611070e8(1,DAT_611077f0);
    iVar3 = FUN_6110870c(0x20,0x1000);
    iVar2 = DAT_61107824;
    if (iVar3 == 0) {
      FUN_611070e8(0xffffffff,DAT_611077f4);
                    /* WARNING: Subroutine does not return */
      FUN_61107094();
    }
LAB_61107758:
    if (*piVar1 != 3) {
      FUN_61108834(iVar3,0,0x40);
      FUN_61100bd8(iVar3,0x40);
      iVar5 = (**(code **)(iVar2 + 0x20))(iVar3,0x40);
      if (iVar5 < 0) goto LAB_611077d2;
      *(undefined1 *)(iVar3 + iVar5) = 0;
      FUN_611070e8(1,DAT_61107808,iVar3);
      *piVar1 = 1;
      for (piVar7 = (int *)*DAT_6110780c; piVar7 != (int *)0x0; piVar7 = (int *)*piVar7) {
        iVar6 = piVar7[2];
        iVar5 = FUN_61109468(iVar3,piVar7[1],iVar6);
        if (iVar5 == 0) {
          (*(code *)piVar7[3])(iVar3 + iVar6,*DAT_61107810,*DAT_61107814);
          if (*DAT_61107818 == '\0') {
            if (*piVar1 != 1) goto LAB_61107758;
            uVar4 = DAT_61107804;
            goto LAB_61107754;
          }
          *DAT_61107818 = '\0';
          FUN_61102300(0xffffffff);
          break;
        }
      }
      uVar4 = DAT_6110781c;
LAB_61107754:
      FUN_6110759c(uVar4);
      goto LAB_61107758;
    }
LAB_611077d2:
    uVar4 = DAT_61107820;
    *piVar1 = 0;
    FUN_611070e8(1,uVar4);
    thunk_FUN_6110c008(iVar3);
  } while( true );
}

