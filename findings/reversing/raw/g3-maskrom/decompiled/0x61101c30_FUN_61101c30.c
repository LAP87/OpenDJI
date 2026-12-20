/* FUN_61101c30 @ 0x61101c30 */

void FUN_61101c30(int *param_1)

{
  int *piVar1;
  
  piVar1 = (int *)param_1[1];
  *piVar1 = *param_1;
  *(int **)(*param_1 + 4) = piVar1;
  param_1[1] = 0;
  *param_1 = 0;
  return;
}

