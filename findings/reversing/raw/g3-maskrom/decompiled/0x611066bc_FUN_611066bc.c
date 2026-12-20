/* FUN_611066bc @ 0x611066bc */

undefined4 FUN_611066bc(int param_1,undefined4 *param_2)

{
  undefined4 uVar1;
  int *piVar2;
  
  piVar2 = (int *)*DAT_61106710;
  if (*piVar2 == 0) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  if (((char)piVar2[9] == '\0') || (piVar2[10] != 0)) {
    uVar1 = 0xffffffff;
  }
  else {
    piVar2[10] = (int)param_2;
    uVar1 = FUN_61105908(*piVar2,*(undefined1 *)(param_1 + 4),*(char *)(param_1 + 6) != '\0',
                         *param_2,param_2[1],DAT_61106720,piVar2);
  }
  return uVar1;
}

