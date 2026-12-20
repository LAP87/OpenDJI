/* FUN_61108a5a @ 0x61108a5a */

int FUN_61108a5a(undefined1 *param_1,uint param_2)

{
  char cVar1;
  char *pcVar2;
  int iVar3;
  uint uVar4;
  
  if ((int)param_2 < 0) {
    *param_1 = 0x2d;
    param_2 = -param_2;
  }
  else {
    *param_1 = 0x2b;
  }
  if ((int)param_2 < 1000) {
    if ((int)param_2 < 100) {
      if ((int)param_2 < 10) {
        iVar3 = 2;
      }
      else {
        iVar3 = 3;
      }
    }
    else {
      iVar3 = 4;
    }
  }
  else {
    iVar3 = 5;
  }
  pcVar2 = param_1 + iVar3;
  do {
    uVar4 = param_2 / 10;
    cVar1 = (char)param_2;
    param_2 = (int)param_2 / 10;
    pcVar2 = pcVar2 + -1;
    *pcVar2 = cVar1 + (char)uVar4 * -10 + '0';
  } while (param_2 != 0);
  return iVar3;
}

