/* FUN_6110254c @ 0x6110254c */

void FUN_6110254c(int param_1,int param_2)

{
  undefined4 *puVar1;
  int *piVar2;
  int local_c;
  
  local_c = param_2;
  FUN_611023cc(&local_c);
  puVar1 = DAT_6110258c;
  *DAT_6110258c = 1;
  piVar2 = *(int **)(param_1 + 8);
  if ((*(int *)(param_1 + 4) != 0) || (piVar2 != (int *)0x0)) {
    *piVar2 = *(int *)(param_1 + 4);
    *(int **)(*(int *)(param_1 + 4) + 4) = piVar2;
    *(undefined4 *)(param_1 + 8) = 0;
    *(undefined4 *)(param_1 + 4) = 0;
  }
  *(undefined4 *)(param_1 + 0x10) = 0;
  *(undefined4 *)(param_1 + 0x14) = 0;
  *(undefined4 *)(param_1 + 0x18) = 0;
  *puVar1 = 0;
  if (local_c << 0x1f < 0) {
    enableIRQinterrupts();
  }
  return;
}

