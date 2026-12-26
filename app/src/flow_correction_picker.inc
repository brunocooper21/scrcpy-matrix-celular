/* Matrix Celular: arquivo modificado/adicionado na adaptação independente do scrcpy v1.24 (2026). Créditos e licença Apache-2.0 do código upstream preservados. */
/* Windows' Common Item Dialog: SetFolder explicitly overrides the last folder
 * used by other Open dialogs. This picker does not change ordinary flow dialogs. */
#include <shobjidl.h>

static HRESULT correction_choose_file(HWND owner,const wchar_t *folder,wchar_t *path,size_t cap){
    /* Use the standard system libraries without adding link-time dependencies. */
    HMODULE ole=LoadLibraryExW(L"ole32.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE shell=LoadLibraryExW(L"shell32.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    typedef HRESULT (WINAPI *ComInit)(LPVOID,DWORD);
    typedef HRESULT (WINAPI *ComCreate)(REFCLSID,LPUNKNOWN,DWORD,REFIID,LPVOID *);
    typedef HRESULT (WINAPI *ShellItemCreate)(PCWSTR,IBindCtx *,REFIID,void **);
    typedef void (WINAPI *ComFree)(LPVOID);
    typedef void (WINAPI *ComUninit)(void);
    #define PICKER_API(module,type,name) ((type)(void(*)(void))GetProcAddress(module,#name))
    HRESULT hr=E_FAIL;
    bool initialized=false;
    IFileOpenDialog *dialog=NULL;
    IShellItem *directory=NULL,*selected=NULL;
    PWSTR result=NULL;
    ComFree free_result=NULL;
    ComUninit uninit=NULL;
    if(!ole||!shell)goto done;
    ComInit init=PICKER_API(ole,ComInit,CoInitializeEx);
    ComCreate create=PICKER_API(ole,ComCreate,CoCreateInstance);
    ShellItemCreate shell_item=PICKER_API(shell,ShellItemCreate,SHCreateItemFromParsingName);
    free_result=PICKER_API(ole,ComFree,CoTaskMemFree);
    uninit=PICKER_API(ole,ComUninit,CoUninitialize);
    #undef PICKER_API
    if(!init||!create||!shell_item||!free_result||!uninit)goto done;

    static const CLSID clsid_open={0xdc1c5a9c,0xe88a,0x4dde,{0xa5,0xa1,0x60,0xf8,0x2a,0x20,0xae,0xf7}};
    static const IID iid_open={0xd57c7288,0xd4ad,0x4768,{0xbe,0x02,0x9d,0x96,0x95,0x32,0xd9,0x60}};
    static const IID iid_item={0x43826d1e,0xe718,0x42ee,{0xbc,0x55,0xa1,0xe2,0x61,0xc3,0x7b,0xfe}};
    static const COMDLG_FILTERSPEC filters[]={{L"Cópias de fluxos",L"*.j5fluxo;*.j5bloco"}};
    FILEOPENDIALOGOPTIONS flags;
    if(FAILED(hr=init(NULL,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE)))goto done;
    initialized=true;
    if(FAILED(hr=create(&clsid_open,NULL,CLSCTX_INPROC_SERVER,&iid_open,(void **)&dialog))||
       FAILED(hr=shell_item(folder,NULL,&iid_item,(void **)&directory))||
       FAILED(hr=dialog->lpVtbl->GetOptions(dialog,&flags))||
       FAILED(hr=dialog->lpVtbl->SetOptions(dialog,flags|FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|
                 FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR|FOS_NODEREFERENCELINKS|FOS_DONTADDTORECENT))||
       FAILED(hr=dialog->lpVtbl->SetTitle(dialog,L"Abrir cópia corrigida"))||
       FAILED(hr=dialog->lpVtbl->SetFileTypes(dialog,1,filters))||
       FAILED(hr=dialog->lpVtbl->SetFolder(dialog,directory))||
       FAILED(hr=dialog->lpVtbl->Show(dialog,owner))||
       FAILED(hr=dialog->lpVtbl->GetResult(dialog,&selected))||
       FAILED(hr=selected->lpVtbl->GetDisplayName(selected,SIGDN_FILESYSPATH,&result)))goto done;
    size_t n=wcslen(result);
    if(n>=cap){hr=HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);goto done;}
    memcpy(path,result,(n+1)*sizeof(*path));
done:
    if(result)free_result(result);
    if(selected)selected->lpVtbl->Release(selected);
    if(directory)directory->lpVtbl->Release(directory);
    if(dialog)dialog->lpVtbl->Release(dialog);
    if(initialized)uninit();
    if(shell)FreeLibrary(shell);
    if(ole)FreeLibrary(ole);
    return hr;
}
