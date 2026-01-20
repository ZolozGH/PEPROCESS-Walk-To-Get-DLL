# GetDllBase_Direct

Kernel-mode helper for retrieving the base address of a loaded module (DLL / EXE) inside a target process by walking the **PEB loader lists**.

This implementation does **not** use `KeStackAttachProcess` and safely reads user-mode memory using `MmCopyVirtualMemory`.

Undocumented Windows structures are referenced using:  
https://www.vergiliusproject.com

---

## Features

- Kernel-mode module enumeration
- No process attachment (`KeStackAttachProcess` not required)
- Safe user-mode memory access
- Case-insensitive module name lookup
- Minimal PEB/LDR structure usage

---

## Internal Layout


---

## Structure Definitions

```cpp
// ------------------------------------------------------------
// Minimal PEB structure
// Source: https://www.vergiliusproject.com/structures/_PEB
// ------------------------------------------------------------
typedef struct _PEB_MIN {
    UCHAR Padding0[0x18];            // Fields before Ldr
    struct _PEB_LDR_DATA* Ldr;       // Loader data
} PEB_MIN, *PPEB_MIN;

// ------------------------------------------------------------
// PEB loader data structure
// Source: https://www.vergiliusproject.com/structures/_PEB_LDR_DATA
// ------------------------------------------------------------
typedef struct _PEB_LDR_DATA {
    UCHAR Padding[0x10];
    LIST_ENTRY InLoadOrderModuleList;
} PEB_LDR_DATA, *PPEB_LDR_DATA;

// ------------------------------------------------------------
// Loader data table entry (one per loaded module)
// Source: https://www.vergiliusproject.com/structures/_LDR_DATA_TABLE_ENTRY
// ------------------------------------------------------------
typedef struct _LDR_DATA_TABLE_ENTRY {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InMemoryOrderLinks;
    LIST_ENTRY InInitializationOrderLinks;
    PVOID DllBase;
    PVOID EntryPoint;
    ULONG SizeOfImage;
    UNICODE_STRING FullDllName;
    UNICODE_STRING BaseDllName;
} LDR_DATA_TABLE_ENTRY, *PLDR_DATA_TABLE_ENTRY;
