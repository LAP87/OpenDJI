/* FUN_61102420 @ 0x61102420 */

undefined4 FUN_61102420(undefined4 param_1,int param_2,undefined4 param_3,undefined4 param_4)

{
  undefined4 *puVar1;
  int *piVar2;
  int iVar3;
  int *piVar4;
  int *piVar5;
  int *piVar6;
  undefined4 uVar7;
  int iVar8;
  
  piVar2 = DAT_611024bc;
  puVar1 = DAT_611024b8;
  uVar7 = 0;
  *DAT_611024b8 = 1;
  while ((((piVar5 = (int *)piVar2[1], piVar5 != piVar2 && (piVar5 != (int *)0x0)) &&
          (piVar6 = piVar5 + -1, piVar6 != (int *)0x0)) && (-1 < param_2 - piVar5[2]))) {
    piVar4 = (int *)piVar5[1];
    iVar8 = piVar5[3];
    *piVar4 = *piVar5;
    iVar3 = *piVar5;
    *puVar1 = 0;
    *(int **)(iVar3 + 4) = piVar4;
    piVar5[1] = 0;
    *piVar5 = 0;
    iVar3 = (*(code *)piVar5[4])(piVar6,param_2,piVar5[5],(code *)piVar5[4],param_4);
    *puVar1 = 1;
    if (iVar3 == 1) {
      uVar7 = 1;
    }
    if (((iVar8 != 0) && (*piVar5 == 0)) && ((piVar5[1] == 0 && (piVar5[3] != 0)))) {
      piVar5[2] = piVar5[3] + param_2;
      FUN_611023e0(piVar6);
    }
  }
  *puVar1 = 0;
  iVar3 = FUN_61101f70(0,param_2,0);
  if (iVar3 == 1) {
    uVar7 = 1;
  }
  return uVar7;
}

