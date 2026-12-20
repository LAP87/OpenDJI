/* FUN_61108668 @ 0x61108668 */

void FUN_61108668(undefined4 param_1,int param_2)

{
  undefined4 *puVar1;
  int ****ppppiVar2;
  int ***pppiVar3;
  int ****ppppiVar4;
  int local_1c;
  int ****local_18;
  int ****local_14;
  
  local_1c = param_2;
  local_18 = (int ****)&local_18;
  local_14 = (int ****)&local_18;
  FUN_61108654(&local_1c);
  ppppiVar2 = DAT_611086d4;
  puVar1 = DAT_611086d0;
  *DAT_611086d0 = 1;
  while (ppppiVar4 = (int ****)ppppiVar2[1], ppppiVar4 != ppppiVar2) {
    pppiVar3 = ppppiVar4[1];
    *pppiVar3 = (int **)*ppppiVar4;
    (*ppppiVar4)[1] = (int **)pppiVar3;
    ppppiVar4[1] = (int ***)0x0;
    *ppppiVar4 = (int ***)&local_18;
    ppppiVar4[1] = (int ***)local_14;
    *local_14 = (int ***)ppppiVar4;
    local_14 = ppppiVar4;
  }
  *puVar1 = 0;
  if (local_1c << 0x1f < 0) {
    enableIRQinterrupts();
  }
  while (ppppiVar2 = local_14, (int *****)local_14 != &local_18) {
    pppiVar3 = local_14[1];
    *pppiVar3 = (int **)*local_14;
    (*local_14)[1] = (int **)pppiVar3;
    local_14[1] = (int ***)0x0;
    *ppppiVar2 = (int ***)0x0;
    FUN_6110c008();
  }
  return;
}

