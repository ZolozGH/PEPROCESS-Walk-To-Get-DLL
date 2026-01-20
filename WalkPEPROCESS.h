#pragma once
#include <ntifs.h>       // Basic kernel types: NTSTATUS, PEPROCESS, UNICODE_STRING, etc.
#include <ntddk.h>       // MmCopyVirtualMemory, LIST_ENTRY
#include <wdf.h>         // Optional if using WDF (not strictly required here)

// ------------------------------------------------------------
// Structs for minimal PEB traversal to get module base address
// ------------------------------------------------------------

// Minimal PEB structure: we only care about Ldr
typedef struct _PEB_MIN {
    UCHAR Padding0[0x18];       // 0x00 → 0x18, covers fields before Ldr
    struct _PEB_LDR_DATA* Ldr;  // 0x18 pointer to PEB_LDR_DATA
} PEB_MIN, * PPEB_MIN;

// PEB_LDR_DATA structure: minimal, only the load order list
typedef struct _PEB_LDR_DATA {
    UCHAR Padding[0x10];                // 0x00 → 0x10, skip non-essential fields
    LIST_ENTRY InLoadOrderModuleList;   // 0x10, list of LDR_DATA_TABLE_ENTRY structures
} PEB_LDR_DATA, * PPEB_LDR_DATA;

// LDR_DATA_TABLE_ENTRY structure: holds module info
typedef struct _LDR_DATA_TABLE_ENTRY {
    LIST_ENTRY InLoadOrderLinks;        // Load order linkage
    LIST_ENTRY InMemoryOrderLinks;      // Memory order linkage
    LIST_ENTRY InInitializationOrderLinks; // Init order linkage
    PVOID DllBase;                      // Base address of the module
    PVOID EntryPoint;                   // Entry point of module
    ULONG SizeOfImage;                  // Module image size
    UNICODE_STRING FullDllName;         // Full path name
    UNICODE_STRING BaseDllName;         // Short name (filename)
} LDR_DATA_TABLE_ENTRY, * PLDR_DATA_TABLE_ENTRY;

// ------------------------------------------------------------
// Helper: Get DLL base address from process by name
// ------------------------------------------------------------
NTSTATUS GetDllBase_Direct(
    PEPROCESS Process,       // Target process
    PCWSTR DllName,          // Name of the DLL (case-insensitive)
    PVOID* DllBaseOut        // Output: base address of the DLL
)
{
    if (!Process || !DllName || !DllBaseOut)
        return STATUS_INVALID_PARAMETER;

    *DllBaseOut = NULL;

    // ----------------------------------------------------------------
    // STEP 1: Get PEB
    // ----------------------------------------------------------------
    // Offset of PEB in EPROCESS is 0x550 in Windows 10 x64 (may change per OS build)
    // You can find this offset by:
    //   1. Loading ntoskrnl.exe in a debugger.
    //   2. Viewing PsGetProcessPeb and finding the offset there. Ex: rax + 550h
    //   3. Noting the offset of the Peb member.
    PPEB_MIN peb = *(PPEB_MIN*)((PUCHAR)Process + 0x550);
    if (!peb)
        return STATUS_NOT_FOUND;

    // Copy PEB to kernel memory
    PEB_MIN pebCopy = { 0 };
    SIZE_T bytes = 0;
    NTSTATUS status = MmCopyVirtualMemory(
        Process,
        peb,
        PsGetCurrentProcess(),
        &pebCopy,
        sizeof(pebCopy),
        KernelMode,
        &bytes
    );
    if (!NT_SUCCESS(status) || !pebCopy.Ldr)
        return STATUS_NOT_FOUND;

    // ----------------------------------------------------------------
    // STEP 2: Copy PEB_LDR_DATA
    // ----------------------------------------------------------------
    PEB_LDR_DATA ldrCopy = { 0 };
    status = MmCopyVirtualMemory(
        Process,
        pebCopy.Ldr,
        PsGetCurrentProcess(),
        &ldrCopy,
        sizeof(ldrCopy),
        KernelMode,
        &bytes
    );
    if (!NT_SUCCESS(status))
        return STATUS_NOT_FOUND;

    // ----------------------------------------------------------------
    // STEP 3: Iterate the InLoadOrderModuleList
    // ----------------------------------------------------------------
    LIST_ENTRY* head = ldrCopy.InLoadOrderModuleList.Flink;
    LIST_ENTRY* current = head;

    while (current) {
        // Copy LDR_DATA_TABLE_ENTRY
        LDR_DATA_TABLE_ENTRY entryCopy = { 0 };
        status = MmCopyVirtualMemory(
            Process,
            CONTAINING_RECORD(current, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks),
            PsGetCurrentProcess(),
            &entryCopy,
            sizeof(entryCopy),
            KernelMode,
            &bytes
        );
        if (!NT_SUCCESS(status)) break;

        // Read the BaseDllName
        if (entryCopy.BaseDllName.Buffer && entryCopy.BaseDllName.Length) {
            WCHAR nameBuffer[260] = { 0 };
            SIZE_T nameLen = min(entryCopy.BaseDllName.Length, sizeof(nameBuffer) - sizeof(WCHAR));

            status = MmCopyVirtualMemory(
                Process,
                entryCopy.BaseDllName.Buffer,
                PsGetCurrentProcess(),
                nameBuffer,
                nameLen,
                KernelMode,
                &bytes
            );

            if (NT_SUCCESS(status)) {
                nameBuffer[nameLen / sizeof(WCHAR)] = L'\0'; // Null-terminate

                if (_wcsicmp(nameBuffer, DllName) == 0) {
                    *DllBaseOut = entryCopy.DllBase;
                    return STATUS_SUCCESS;
                }
            }
        }

        // Stop if we've looped through the entire list
        if (entryCopy.InLoadOrderLinks.Flink == head) break;
        current = entryCopy.InLoadOrderLinks.Flink;
    }

    return STATUS_NOT_FOUND;
}
