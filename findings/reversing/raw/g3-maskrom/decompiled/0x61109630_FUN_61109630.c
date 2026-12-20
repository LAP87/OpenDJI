/* FUN_61109630 @ 0x61109630 */

int FUN_61109630(int param_1,int param_2,int param_3)

{
  char *pcVar1;
  int iVar2;
  char cVar3;
  
  iVar2 = 0;
  while (iVar2 != param_3) {
    pcVar1 = (char *)(param_1 + iVar2);
    cVar3 = *pcVar1 - *(char *)(param_2 + iVar2);
    if ((cVar3 != '\0') || (iVar2 = iVar2 + 1, *pcVar1 == '\0')) goto LAB_6110964e;
  }
  cVar3 = '\0';
LAB_6110964e:
  return (int)cVar3;
}

