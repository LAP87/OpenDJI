/* FUN_611011ec @ 0x611011ec */

undefined4 FUN_611011ec(void)

{
  undefined4 uVar1;
  undefined4 *puVar2;
  int *piVar3;
  int *piVar4;
  int *piVar5;
  int iVar6;
  int iVar7;
  
  FUN_61108568();
  uVar1 = DAT_61101200;
  FUN_611070e8(1,DAT_6110793c);
  if (DAT_61107940 != 0) {
    thunk_FUN_61106850();
  }
  iVar6 = FUN_61103720();
  if (iVar6 == 0) {
    FUN_611036b4();
  }
  iVar6 = DAT_61107948;
  *DAT_61107944 = uVar1;
  *DAT_6110794c = 0x40000000;
  puVar2 = DAT_61107954;
  *(undefined4 *)(iVar6 + 0x10) = DAT_61107950;
  *(undefined4 *)(iVar6 + 0x14) = DAT_61107958;
  *puVar2 = DAT_6110795c;
  puVar2[1] = DAT_61107960;
  puVar2[2] = DAT_61107964;
  puVar2[3] = DAT_61107968;
  puVar2[4] = DAT_6110796c;
  puVar2[6] = DAT_61107970;
  puVar2[7] = DAT_61107974;
  puVar2[8] = DAT_61107978;
  puVar2[9] = DAT_6110797c;
  iVar6 = FUN_611061d8();
  if (iVar6 == 0) {
    FUN_61101a48(DAT_61107980,0,1);
    piVar3 = DAT_61107988;
    FUN_61101a48(DAT_61107984,0,1);
    iVar6 = (*(code *)puVar2[4])(1,0x200);
    *piVar3 = iVar6;
    if (iVar6 != 0) {
      iVar6 = (*(code *)puVar2[4])(2,0x200);
      piVar4 = DAT_6110798c;
      *DAT_6110798c = iVar6;
      piVar5 = DAT_61107990;
      if (iVar6 != 0) {
        iVar7 = *piVar3;
        DAT_61107990[1] = iVar6;
        *piVar5 = iVar7;
        piVar5 = DAT_61107994;
        iVar6 = (*(code *)puVar2[6])();
        *piVar5 = iVar6;
        if (iVar6 != 0) {
          iVar6 = (*(code *)puVar2[1])(DAT_61107998);
          if (iVar6 == 0) {
            FUN_6110749c(DAT_6110799c,DAT_611079a0);
            FUN_6110749c(DAT_611079a4,DAT_611079a8);
            FUN_611074c8(DAT_611079b0,DAT_611079ac);
            (*(code *)puVar2[2])();
            iVar6 = FUN_611085d4();
            if (iVar6 == 0) {
              return 0;
            }
            FUN_611070e8(0xffffffff,DAT_611079b4,iVar6);
            return 0;
          }
          (*(code *)puVar2[7])(*piVar5);
        }
        (*(code *)puVar2[5])(*piVar4);
      }
      (*(code *)puVar2[5])(*piVar3);
    }
  }
  else {
    (*(code *)puVar2[3])();
  }
  return 0xffffffff;
}

