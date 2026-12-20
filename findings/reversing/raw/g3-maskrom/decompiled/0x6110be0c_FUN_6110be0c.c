/* FUN_6110be0c @ 0x6110be0c */

void FUN_6110be0c(int *param_1)

{
  int *piVar1;
  
  piVar1 = (int *)param_1[1];
  *piVar1 = *param_1;
  *(int **)(*param_1 + 4) = piVar1;
  param_1[1] = 0;
  *param_1 = 0;
  return;
}

