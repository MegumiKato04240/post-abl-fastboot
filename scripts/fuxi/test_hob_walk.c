/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef NULL
#include <PiPei.h>
#include <Library/HobLib.h>
#include <Library/MemoryMapHelperLib.h>

#define ASSERT(Condition) Require((Condition), "legacy assertion")

static _Alignas(8) UINT8 Arena[4096];
static VOID *HobList;
static ARM_MEMORY_REGION_DESCRIPTOR_EX TestHeap;
static EFI_STATUS MapStatus;
static UINTN AllocationCount;
static BOOLEAN FailAllocation;
static UINTN Cases;

static void Require(int Condition, const char *Message)
{
  if (!Condition) {
    fprintf(stderr, "FAIL %s\n", Message);
    exit(1);
  }
}

VOID *EFIAPI GetHobList(VOID)
{
  return HobList;
}

EFI_STATUS EFIAPI LocateMemoryMapAreaByName(
  CHAR8 *Name, ARM_MEMORY_REGION_DESCRIPTOR_EX *Region)
{
  Require(strcmp(Name, "DXE Heap") == 0, "unexpected map request");
  if (!EFI_ERROR(MapStatus)) {
    *Region = TestHeap;
  }
  return MapStatus;
}

static VOID *Append(UINT16 Type, UINT16 Length)
{
  EFI_HOB_HANDOFF_INFO_TABLE *Handoff = (VOID *)Arena;
  EFI_HOB_GENERIC_HEADER *Header = (VOID *)(UINTN)Handoff->EfiEndOfHobList;
  UINTN Next = Handoff->EfiEndOfHobList + Length;
  Require(Next + sizeof(*Header) <= Handoff->EfiFreeMemoryTop, "test append capacity");
  memset(Header, 0, Length);
  Header->HobType = Type;
  Header->HobLength = Length;
  EFI_HOB_GENERIC_HEADER *End = (VOID *)Next;
  End->HobType = EFI_HOB_TYPE_END_OF_HOB_LIST;
  End->HobLength = sizeof(*End);
  End->Reserved = 0;
  Handoff->EfiEndOfHobList = Next;
  Handoff->EfiFreeMemoryBottom = Next + sizeof(*End);
  return Header;
}

VOID EFIAPI BuildMemoryAllocationHob(
  EFI_PHYSICAL_ADDRESS Base, UINT64 Length, EFI_MEMORY_TYPE Type)
{
  AllocationCount++;
  if (FailAllocation) {
    return;
  }
  EFI_HOB_MEMORY_ALLOCATION *Hob = Append(
    EFI_HOB_TYPE_MEMORY_ALLOCATION, sizeof(EFI_HOB_MEMORY_ALLOCATION));
  Hob->AllocDescriptor.MemoryBaseAddress = Base;
  Hob->AllocDescriptor.MemoryLength = Length;
  Hob->AllocDescriptor.MemoryType = Type;
}

/* PLATFORM_HOB_IMPLEMENTATION */
/* LEGACY_HOB_IMPLEMENTATION */

static EFI_HOB_HANDOFF_INFO_TABLE *Reset(VOID)
{
  memset(Arena, 0, sizeof(Arena));
  memset(&TestHeap, 0, sizeof(TestHeap));
  TestHeap.Address = (UINTN)Arena;
  TestHeap.Length = sizeof(Arena);
  HobList = Arena;
  AllocationCount = 0;
  MapStatus = EFI_SUCCESS;
  FailAllocation = FALSE;
  EFI_HOB_HANDOFF_INFO_TABLE *Handoff = (VOID *)Arena;
  Handoff->Header.HobType = EFI_HOB_TYPE_HANDOFF;
  Handoff->Header.HobLength = sizeof(*Handoff);
  Handoff->Version = EFI_HOB_HANDOFF_TABLE_VERSION;
  Handoff->EfiMemoryBottom = (UINTN)Arena;
  Handoff->EfiMemoryTop = (UINTN)Arena + sizeof(Arena);
  Handoff->EfiFreeMemoryTop = Handoff->EfiMemoryTop;
  Handoff->EfiEndOfHobList = (UINTN)(Handoff + 1);
  Handoff->EfiFreeMemoryBottom = Handoff->EfiEndOfHobList + sizeof(EFI_HOB_GENERIC_HEADER);
  EFI_HOB_GENERIC_HEADER *End = (VOID *)(UINTN)Handoff->EfiEndOfHobList;
  End->HobType = EFI_HOB_TYPE_END_OF_HOB_LIST;
  End->HobLength = sizeof(*End);
  return Handoff;
}

static EFI_HOB_FIRMWARE_VOLUME2 *AppendFv(UINT64 Base, UINT64 Length)
{
  EFI_HOB_FIRMWARE_VOLUME2 *Fv = Append(EFI_HOB_TYPE_FV2, sizeof(*Fv));
  Fv->BaseAddress = Base;
  Fv->Length = Length;
  return Fv;
}

static void ExpectError(const char *Name, EFI_STATUS Expected)
{
  UINT8 Before[sizeof(Arena)];
  memcpy(Before, Arena, sizeof(Before));
  EFI_STATUS Status = BuildMemHobForFv(EFI_HOB_TYPE_FV2);
  Require(Status == Expected, Name);
  Require(memcmp(Arena, Before, sizeof(Arena)) == 0, "error changed HOB memory");
  Require(AllocationCount == 0, "error appended an allocation");
  Cases++;
}

static void TestValid(VOID)
{
  EFI_HOB_HANDOFF_INFO_TABLE *Handoff = Reset();
  Require(BuildMemHobForFv(EFI_HOB_TYPE_FV2) == EFI_SUCCESS, "empty HOB list");
  Require(AllocationCount == 0, "empty list allocated");
  Cases++;
  Reset();
  Append(EFI_HOB_TYPE_RESOURCE_DESCRIPTOR, sizeof(EFI_HOB_RESOURCE_DESCRIPTOR));
  Append(EFI_HOB_TYPE_FV, sizeof(EFI_HOB_FIRMWARE_VOLUME));
  Append(0x1234, sizeof(EFI_HOB_GENERIC_HEADER));
  Require(BuildMemHobForFv(EFI_HOB_TYPE_FV2) == EFI_SUCCESS, "no FV2 list");
  Require(AllocationCount == 0, "ordinary FV allocated");
  Cases++;
  Handoff = Reset();
  AppendFv(0xc7cc0000, 0x2001);
  Append(EFI_HOB_TYPE_GUID_EXTENSION, sizeof(EFI_HOB_GUID_TYPE));
  AppendFv(0xc8000000, 0x4000);
  UINTN OriginalEnd = Handoff->EfiEndOfHobList;
  Require(BuildMemHobForFv(EFI_HOB_TYPE_FV2) == EFI_SUCCESS, "multiple FV2");
  Require(AllocationCount == 2, "wrong FV2 allocation count");
  Require(Handoff->EfiEndOfHobList == OriginalEnd + 2 * sizeof(EFI_HOB_MEMORY_ALLOCATION),
          "appended records were scanned again");
  EFI_HOB_MEMORY_ALLOCATION *First = (VOID *)OriginalEnd;
  EFI_HOB_MEMORY_ALLOCATION *Second = First + 1;
  Require(First->AllocDescriptor.MemoryBaseAddress == 0xc7cc0000 &&
          First->AllocDescriptor.MemoryLength == 0x3000 &&
          Second->AllocDescriptor.MemoryBaseAddress == 0xc8000000 &&
          Second->AllocDescriptor.MemoryLength == 0x4000 &&
          First->AllocDescriptor.MemoryType == EfiBootServicesData, "FV2 values changed");
  Cases++;
}

static void TestInvalid(VOID)
{
  EFI_HOB_HANDOFF_INFO_TABLE *Handoff;
  EFI_HOB_GENERIC_HEADER *Header;
  EFI_HOB_FIRMWARE_VOLUME2 *Fv;
  Reset(); HobList = NULL; ExpectError("null pointer", EFI_COMPROMISED_DATA);
  Reset(); HobList = Arena + 1; ExpectError("unaligned pointer", EFI_COMPROMISED_DATA);
  Reset(); HobList = (VOID *)((UINTN)Arena - 8); ExpectError("pointer below heap", EFI_COMPROMISED_DATA);
  Reset(); HobList = Arena + sizeof(Arena) - 8; ExpectError("truncated handoff", EFI_COMPROMISED_DATA);
  Reset(); MapStatus = EFI_NOT_FOUND; ExpectError("missing heap", EFI_NOT_FOUND);
  Reset(); TestHeap.Length = 8; ExpectError("short heap", EFI_COMPROMISED_DATA);
  Reset(); TestHeap.Address = MAX_UINT64 - 7; ExpectError("overflowing heap", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->Header.HobType = EFI_HOB_TYPE_FV; ExpectError("wrong PHIT type", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->Header.HobLength = 0; ExpectError("zero PHIT size", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->Version++; ExpectError("wrong PHIT version", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->EfiMemoryBottom++; ExpectError("wrong heap bottom", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->EfiMemoryTop--; ExpectError("wrong heap top", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->EfiEndOfHobList = (UINTN)Arena; ExpectError("end before records", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->EfiEndOfHobList = Handoff->EfiMemoryTop; ExpectError("end beyond heap", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->EfiEndOfHobList++; ExpectError("unaligned end", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->EfiFreeMemoryBottom++; ExpectError("free bottom mismatch", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->EfiFreeMemoryTop = Handoff->EfiFreeMemoryBottom - 1; ExpectError("inverted free range", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Handoff->EfiFreeMemoryTop++; ExpectError("free top beyond heap", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Header = (VOID *)(UINTN)Handoff->EfiEndOfHobList; Header->HobType = 0; ExpectError("missing terminator", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Header = (VOID *)(UINTN)Handoff->EfiEndOfHobList; Header->HobLength = 0; ExpectError("zero terminator size", EFI_COMPROMISED_DATA);
  Handoff = Reset(); Header = (VOID *)(UINTN)Handoff->EfiEndOfHobList; Header->Reserved = 1; ExpectError("terminator reserved field", EFI_COMPROMISED_DATA);
  Reset(); Header = Append(0x1234, 8); Header->HobLength = 0; ExpectError("zero record size", EFI_COMPROMISED_DATA);
  Reset(); Header = Append(0x1234, 8); Header->HobLength = 4; ExpectError("short record", EFI_COMPROMISED_DATA);
  Reset(); Header = Append(0x1234, 16); Header->HobLength = 9; ExpectError("unaligned record", EFI_COMPROMISED_DATA);
  Reset(); Header = Append(0x1234, 8); Header->HobLength = 16; ExpectError("record crosses end", EFI_COMPROMISED_DATA);
  Reset(); Header = Append(0x1234, 8); Header->Reserved = 1; ExpectError("record reserved field", EFI_COMPROMISED_DATA);
  Reset(); Append(EFI_HOB_TYPE_END_OF_HOB_LIST, 8); ExpectError("premature terminator", EFI_COMPROMISED_DATA);
  Reset(); Append(EFI_HOB_TYPE_HANDOFF, sizeof(EFI_HOB_HANDOFF_INFO_TABLE)); ExpectError("second PHIT", EFI_COMPROMISED_DATA);
  Reset(); Append(EFI_HOB_TYPE_FV2, 8); ExpectError("truncated FV2", EFI_COMPROMISED_DATA);
  Reset(); AppendFv(0xc7cc0000, 0); ExpectError("zero FV2 length", EFI_COMPROMISED_DATA);
  Reset(); AppendFv(0xc7cc0001, 4096); ExpectError("unaligned FV2 base", EFI_COMPROMISED_DATA);
  Reset(); AppendFv(0xc7cc0000, MAX_UINT64); ExpectError("FV2 rounding overflow", EFI_COMPROMISED_DATA);
  Reset(); AppendFv(MAX_UINT64 - 4095, 4096); ExpectError("FV2 range overflow", EFI_COMPROMISED_DATA);
  Handoff = Reset(); AppendFv(0xc7cc0000, 4096); Handoff->EfiFreeMemoryTop = Handoff->EfiFreeMemoryBottom; ExpectError("no append space", EFI_OUT_OF_RESOURCES);
  Reset(); Fv = AppendFv(0xc7cc0000, 4096); (void)Fv; Header = Append(0x1234, 8); Header->HobLength = 0; ExpectError("late corruption must precede allocation", EFI_COMPROMISED_DATA);
  Reset(); Require(BuildMemHobForFv(EFI_HOB_TYPE_FV) == EFI_INVALID_PARAMETER, "wrong requested type"); Cases++;
  Reset(); AppendFv(0xc7cc0000, 4096); FailAllocation = TRUE;
  Require(BuildMemHobForFv(EFI_HOB_TYPE_FV2) == EFI_OUT_OF_RESOURCES && AllocationCount == 1,
          "allocation builder failure was ignored"); Cases++;
}

static UINT32 RandomState = 0x5ad18e27;
static UINT32 NextRandom(VOID)
{
  RandomState ^= RandomState << 13;
  RandomState ^= RandomState >> 17;
  RandomState ^= RandomState << 5;
  return RandomState;
}

static void TestMutations(VOID)
{
  for (UINTN Iteration = 0; Iteration < 50000; Iteration++) {
    EFI_HOB_HANDOFF_INFO_TABLE *Handoff = Reset();
    Append(EFI_HOB_TYPE_RESOURCE_DESCRIPTOR, sizeof(EFI_HOB_RESOURCE_DESCRIPTOR));
    AppendFv(0xc7cc0000, 4096);
    Append(0x1234, 8);
    AppendFv(0xc8000000, 8192);
    UINTN Used = Handoff->EfiFreeMemoryBottom - (UINTN)Arena;
    UINTN Changes = 1 + NextRandom() % 4;
    for (UINTN Change = 0; Change < Changes; Change++) {
      Arena[NextRandom() % Used] ^= (UINT8)(1 + NextRandom() % 255);
    }
    UINT8 Before[sizeof(Arena)];
    memcpy(Before, Arena, sizeof(Before));
    EFI_STATUS Status = BuildMemHobForFv(EFI_HOB_TYPE_FV2);
    if (EFI_ERROR(Status)) {
      Require(AllocationCount == 0 && memcmp(Arena, Before, sizeof(Arena)) == 0,
              "mutation error changed HOB list");
    }
  }
}

int main(int Argc, char **Argv)
{
  if (Argc == 2 && strcmp(Argv[1], "--legacy-zero-length") == 0) {
    Reset();
    EFI_HOB_GENERIC_HEADER *Header = Append(0x1234, 8);
    Header->HobLength = 0;
    LegacyGetNextHob(EFI_HOB_TYPE_FV2, Arena);
    return 2;
  }
  TestValid();
  TestInvalid();
  TestMutations();
  printf("PASS %zu cases and 50000 deterministic mutations under ASan/UBSan\n", (size_t)Cases);
  return 0;
}
