/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Parsing:
// 1. Volume descriptors, they say which file systems are present: ISO 9660,
//    UDF (e.g. Blu-ray discs) or both (e.g. DVD Video discs)
// 2. Directories needed by the parsers of the content
// 3. The parser which recognizes the names of the files is selected, then it
//    requests the files it needs and it merges them
//
// Each step adds the parts of the image to read, they are read by order of
// position in order to limit the count of seeks
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
// Pre-compilation
#include "MediaInfo/PreComp.h"
#ifdef __BORLANDC__
    #pragma hdrstop
#endif
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/Setup.h"
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#if defined(MEDIAINFO_ISO9660_YES)
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/Archive/File_Iso9660.h"
#if defined(MEDIAINFO_BDMV_YES)
    #include "MediaInfo/Multiple/File_Bdmv.h"
#endif
#if defined(MEDIAINFO_DVDV_YES)
    #include "MediaInfo/Multiple/File_Dvdv.h"
#endif
#include "MediaInfo/MediaInfo_Config_MediaInfo.h"
#include "MediaInfo/MediaInfo_Internal.h"
#include <algorithm>
//---------------------------------------------------------------------------

namespace MediaInfoLib
{

//***************************************************************************
// Infos
//***************************************************************************

//---------------------------------------------------------------------------
static const int64u Sector_Size=2048;
static const int64u VolumeDescriptors_Offset=16*Sector_Size;
static const int64u Udf_Anchor_Offset=256*Sector_Size;

//---------------------------------------------------------------------------
namespace VolumeDescriptors
{
    const int64u BEA01=0x4245413031LL;
    const int64u BOOT2=0x424F4F5432LL;
    const int64u CD001=0x4344303031LL;
    const int64u CDW02=0x4344573032LL;
    const int64u NSR02=0x4E53523032LL;
    const int64u NSR03=0x4E53523033LL;
    const int64u TEA01=0x5445413031LL;
}

//---------------------------------------------------------------------------
static const char* VolumeDescriptor_Name(int64u Identifier, int8u Type) // NULL if unknown
{
    switch (Identifier)
    {
        case VolumeDescriptors::BEA01 : return "Beginning Extended Area Descriptor";
        case VolumeDescriptors::BOOT2 : return "Boot Descriptor";
        case VolumeDescriptors::CD001 :
            switch (Type)
            {
                case 0x00 : return "Boot Record";
                case 0x01 : return "Primary Volume Descriptor";
                case 0x02 : return "Supplementary Volume Descriptor";
                case 0x03 : return "Volume Partition Descriptor";
                case 0xFF : return "Volume Descriptor Set Terminator";
                default   : return "Volume Descriptor";
            }
        case VolumeDescriptors::CDW02 : return "ECMA-168 Volume Descriptor";
        case VolumeDescriptors::NSR02 :
        case VolumeDescriptors::NSR03 : return "NSR Descriptor";
        case VolumeDescriptors::TEA01 : return "Terminating Extended Area Descriptor";
        default                       : return NULL;
    }
}

//---------------------------------------------------------------------------
namespace Udf
{
    const int16u PrimaryVolumeDescriptor=1;
    const int16u AnchorVolumeDescriptorPointer=2;
    const int16u VolumeDescriptorPointer=3;
    const int16u ImplementationUseVolumeDescriptor=4;
    const int16u PartitionDescriptor=5;
    const int16u LogicalVolumeDescriptor=6;
    const int16u UnallocatedSpaceDescriptor=7;
    const int16u TerminatingDescriptor=8;
    const int16u FileSetDescriptor=256;
    const int16u FileIdentifierDescriptor=257;
    const int16u AllocationExtentDescriptor=258;
    const int16u FileEntry=261;
    const int16u ExtendedFileEntry=266;
}

//---------------------------------------------------------------------------
#if MEDIAINFO_TRACE
static const char* Udf_Tag_Name(int16u Identifier)
{
    switch (Identifier)
    {
        case Udf::PrimaryVolumeDescriptor : return "Primary Volume Descriptor";
        case Udf::AnchorVolumeDescriptorPointer : return "Anchor Volume Descriptor Pointer";
        case Udf::VolumeDescriptorPointer : return "Volume Descriptor Pointer";
        case Udf::ImplementationUseVolumeDescriptor : return "Implementation Use Volume Descriptor";
        case Udf::PartitionDescriptor : return "Partition Descriptor";
        case Udf::LogicalVolumeDescriptor : return "Logical Volume Descriptor";
        case Udf::UnallocatedSpaceDescriptor : return "Unallocated Space Descriptor";
        case Udf::TerminatingDescriptor : return "Terminating Descriptor";
        case Udf::FileSetDescriptor : return "File Set Descriptor";
        case Udf::FileIdentifierDescriptor : return "File Identifier Descriptor";
        case Udf::AllocationExtentDescriptor : return "Allocation Extent Descriptor";
        case Udf::FileEntry : return "File Entry";
        case Udf::ExtendedFileEntry : return "Extended File Entry";
        default : return "Unknown";
    }
}
#endif //MEDIAINFO_TRACE

//---------------------------------------------------------------------------
static bool Name_IsDirectory(const std::string& Name)
{
    return Name.empty() || Name.back()=='/';
}

//---------------------------------------------------------------------------
static std::string TimeZone_Text(int16s Minutes)
{
    if (!Minutes)
        return "Z";
    const int16u Value=(int16u)(Minutes<0?-Minutes:Minutes);
    return (Minutes<0?'-':'+')+To_Text_Digits(Value/60, 2)+':'+To_Text_Digits(Value%60, 2);
}

//***************************************************************************
// Streams management
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::Streams_Accept()
{
    Fill(Stream_General, 0, General_Format, IsIso13346?"ISO 13346":"ISO 9660");
}

//---------------------------------------------------------------------------
void File_Iso9660::Streams_Finish()
{
    #if MEDIAINFO_TRACE
        Trace_Activated=Trace_Activated_Save;
    #endif //MEDIAINFO_TRACE

    //File not completely read (interrupted parsing)
    Read_File_End();

    //Volume
    if (IsIso13346 || (IsUdf && Phase==Phase_Files))
    {
        const auto& Title=Udf_LogicalVolumeIdentifier.empty()?Udf_VolumeIdentifier:Udf_LogicalVolumeIdentifier;
        if (!Title.empty())
            Fill(Stream_General, 0, General_Title, Title, true);
        if (!Udf_ApplicationIdentifier.empty())
            Fill(Stream_General, 0, General_Encoded_Application, Udf_ApplicationIdentifier, true);
        if (!Udf_RecordingDate.empty())
            Fill(Stream_General, 0, General_Encoded_Date, Udf_RecordingDate, true);
    }

    //Content
    if (Phase!=Phase_Files)
        return;
    const string Format=Retrieve_Value(Stream_General, 0, General_Format).To_UTF8();
    const Variant FileSize=Retrieve_Value(Stream_General, 0, General_FileSize);
    Clear(Stream_General, 0, General_Format);
    Parser.front()->Disc_Finish();
    const string Content_Format=Retrieve_Value(Stream_General, 0, General_Format).To_UTF8();
    Fill(Stream_General, 0, General_Format, Content_Format.empty()?Format:(Format+" / "+Content_Format), true);
    Fill(Stream_General, 0, General_FileSize, FileSize, true);
    Clear(Stream_General, 0, General_OverallBitRate);
}

//***************************************************************************
// File header
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::FileHeader_Parse()
{
    //Element_Size
    if (Buffer_Size<VolumeDescriptors_Offset+8)
    {
        Element_WaitForMoreData();
        return;
    }

    switch (CC8(Buffer+(size_t)VolumeDescriptors_Offset))
    {
        case 0x0042454130310100LL: //0x00+"BEA01"+0x0100 (ECMA-167 / ISO-13346, UDF)
            IsIso13346=true;
            break;
        case 0x0143443030310100LL: //0x01+"CD001"+0x0100 (ECMA-119 / ISO-9660, CDROM)
            break;
        default:
            Reject("ISO 9660");
            return;
    }
    Skip_XX(VolumeDescriptors_Offset,                           "System area");

    //All should be OK...
    Accept("ISO 9660");

    //Temp
    Read.Part=Part_VolumeDescriptor;
    Read_Offset=VolumeDescriptors_Offset;
    #if MEDIAINFO_TRACE
        Trace_Activated_Save=Trace_Activated;
    #endif //MEDIAINFO_TRACE
}

//***************************************************************************
// Buffer - Per element
//***************************************************************************

//---------------------------------------------------------------------------
bool File_Iso9660::Header_Begin()
{
    //Next part to parse
    if (Read.Part==Part_VolumeDescriptor)
    {
        //There is no count of volume descriptors, the end is the first sector with something else
        const bool IsComplete=Buffer_Offset+6<=Buffer_Size;
        if (!IsComplete && File_Offset+Buffer_Size<File_Size)
            return false; //Must wait for more data
        if (!IsComplete || !VolumeDescriptor_Name(CC5(Buffer+Buffer_Offset+1), Buffer[Buffer_Offset]))
            Read_Next();
    }
    else if (!Read_Seek(Read.Pos)) //No more available
    {
        Read_File_End();
        Read_Next();
    }
    if (Status[IsFinished] || Read.Part==Part_None)
        return false;

    #if MEDIAINFO_TRACE
        Trace_Activated=Trace_Activated_Save && !Read.IsStream; //It is too big
    #endif //MEDIAINFO_TRACE

    //Position
    if (Read_Offset>=File_Offset && Read_Offset<File_Offset+Buffer_Size)
    {
        Buffer_Offset=(size_t)(Read_Offset-File_Offset);
        return true;
    }
    if (Read_CanJump())
        GoTo(Read_Offset);
    else
        Buffer_Offset=Buffer_Size; //This data is not needed
    return false;
}

//---------------------------------------------------------------------------
void File_Iso9660::Header_Parse()
{
    //Parsing
    int64u Code=Read.Part, Size;
    if (Read.Part==Part_VolumeDescriptor)
    {
        int8u Type;
        Get_B1 (Type,                                           "Volume Descriptor Type");
        Get_C5 (Code,                                           "Standard Identifier");
        Skip_B1(                                                "Volume Descriptor Version");
        Code=(Code<<8)|Type;
        Size=Sector_Size;
    }
    else
    {
        Size=Read_Size;
        if (Read.Part==Part_File)
        {
            if (Read.MI->Config.File_StopAfterFilled_Get())
                Size=std::min(Size, Sector_Size); //It stops at the same place whatever is the size of the buffer
            else
                Size=std::min(Size, (int64u)std::min(Buffer_Size-Buffer_Offset, (size_t)1024*1024)); //Not more because the parser may copy it at each small jump
        }
    }

    Header_Fill_Code(Code);
    Header_Fill_Size(Size);
}

//---------------------------------------------------------------------------
void File_Iso9660::Data_Parse()
{
    //Parsing
    switch (Read.Part)
    {
        case Part_VolumeDescriptor : VolumeDescriptor(); break;
        case Part_File             : File(); break;
        default                    : FileSystem();
    }

    //Jumping to the next part to parse, if it is not the next data in the buffer
    if (Status[IsFinished] || Read_Offset==File_Offset+Buffer_Offset+Element_Size)
        return;
    const bool IsInBuffer=Read_Offset>=File_Offset && Read_Offset<File_Offset+Buffer_Size;
    if (IsInBuffer?(Buffer_Offset+Element_Size>=Buffer_Size):Read_CanJump()) //Else see Header_Begin()
        GoTo(Read_Offset);
}

//***************************************************************************
// Elements - ISO 9660
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::VolumeDescriptor()
{
    Element_Name1(VolumeDescriptor_Name(Element_Code>>8, (int8u)Element_Code));

    //Parsing
    switch (Element_Code)
    {
        case (VolumeDescriptors::CD001<<8)|0x01 : VolumeDescriptor_Primary(); break;
        case (VolumeDescriptors::NSR02<<8)|0x00 :
        case (VolumeDescriptors::NSR03<<8)|0x00 : Udf_IsPresent=true; //Fall through
        default                                 : Skip_XX(Element_Size, "Data");
    }

    Read_Offset=File_Offset+Buffer_Offset+Element_Size;
}

//---------------------------------------------------------------------------
void File_Iso9660::VolumeDescriptor_Primary()
{
    //Parsing
    string VolumeIdentifier, PublisherIdentifier, ApplicationIdentifier, CreationDateTime;
    int32u Volume_Space_Size;
    record Record;
    Skip_L1(                                                    "Unused field");
    Skip_Local(32,                                              "System Identifier");
    Get_Local (32, VolumeIdentifier,                            "Volume Identifier");
    Skip_XX(8,                                                  "Unused field");
    Get_D4 (Volume_Space_Size,                                  "Volume Space Size"); Param_Info2(Volume_Space_Size*(int64u)Logical_Block_Size, " bytes");
    Skip_XX(32,                                                 "Unused field");
    Skip_D2(                                                    "Volume Set Size");
    Skip_D2(                                                    "Volume Sequence Number");
    Get_D2 (Logical_Block_Size,                                 "Logical Block Size");
    if (!Logical_Block_Size)
    {
        Trusted_IsNot("Logical Block Size");
        Logical_Block_Size=2048;
    }
    Skip_D4(                                                    "Path Table Size");
    Skip_L4(                                                    "Location of Occurrence of Type L Path Table");
    Skip_L4(                                                    "Location of Optional Occurrence of Type L Path Table");
    Skip_B4(                                                    "Location of Occurrence of Type M Path Table");
    Skip_B4(                                                    "Location of Optional Occurrence of Type M Path Table");
    Get_DirectoryRecord(34, Record,                             "Directory Record for Root Directory");
    Skip_Local(128,                                             "Volume Set Identifier");
    Get_Local (128, PublisherIdentifier,                        "Publisher Identifier");
    Skip_Local(128,                                             "Data Preparer Identifier");
    Get_Local (128, ApplicationIdentifier,                      "Application Identifier");
    Skip_Local(37,                                              "Copyright File Identifier");
    Skip_Local(37,                                              "Abstract File Identifier");
    Skip_Local(37,                                              "Bibliographic File Identifier");
    Get_DateTime(CreationDateTime,                              "Volume Creation Date and Time");
    Skip_DateTime(                                              "Volume Modification Date and Time");
    Skip_DateTime(                                              "Volume Expiration Date and Time");
    Skip_DateTime(                                              "Volume Effective Date and Time");
    Skip_B1(                                                    "File Structure Version");
    Skip_XX(Element_Size-Element_Offset,                        "Reserved");

    FILLING_BEGIN();
        if (!RootDirectory.empty())
            return; //Copy of the first one
        Extents_Add(RootDirectory, Record.Extent.Offset, Record.Extent.Size);

        Fill(Stream_General, 0, General_Title, Text_Trim(VolumeIdentifier));
        Fill(Stream_General, 0, General_Publisher, Text_Trim(PublisherIdentifier));
        Fill(Stream_General, 0, General_Encoded_Application, Text_Trim(ApplicationIdentifier));
        Fill(Stream_General, 0, General_Encoded_Date, CreationDateTime);
    FILLING_END();
}

//---------------------------------------------------------------------------
void File_Iso9660::Directory()
{
    Element_Name("Directory");

    //Parsing
    string Previous_Name; //If its content continues in the next record
    while (Element_Offset<Element_Size)
    {
        //A record is in only one sector, there is a padding if the next record is too big for the end of the sector
        const int64u Sector_Remain=std::min(Sector_Size-Element_Offset%Sector_Size, Element_Size-Element_Offset);
        int8u Size;
        Peek_L1(Size);
        if (Size<34 || Size>Sector_Remain)
        {
            Skip_XX(Sector_Remain,                              "Padding");
            continue;
        }
        record Record;
        Get_DirectoryRecord(Size, Record,                       "Directory Record");

        if (Record.Name.empty() || (Record.Flags&0x04)) //This directory, parent directory, associated file
            continue;
        string Name=Read.Name+Record.Name;
        if (Record.Flags&0x02)
            Name+='/';
        if (Name==Previous_Name)
            Extents_Add(Files[Name], Record.Extent.Offset, Record.Extent.Size);
        else
        {
            extents Extents;
            Extents_Add(Extents, Record.Extent.Offset, Record.Extent.Size);
            Files_Add(Name, std::move(Extents));
        }
        if (Record.Flags&0x80) //E.g. file with more than 4 GiB
            Previous_Name=Name;
        else
            Previous_Name.clear();
    }
}

//***************************************************************************
// Elements - UDF
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::Udf_Anchor()
{
    Element_Name("Anchor Volume Descriptor Pointer");

    //Parsing
    extent Main={}, Reserve={};
    int16u Identifier=0;
    Skip_XX(std::min(Udf_Anchor_Offset-Udf_Offset, Element_Size), "Volume descriptors"); //Parsed after
    if (Element_Offset<Element_Size)
        Get_Udf_Tag(Identifier);
    if (Identifier==Udf::AnchorVolumeDescriptorPointer)
    {
        Get_Udf_ExtentAD(Main,                                  "Main Volume Descriptor Sequence Extent");
        Get_Udf_ExtentAD(Reserve,                               "Reserve Volume Descriptor Sequence Extent");
    }
    Skip_XX(Element_Size-Element_Offset,                        "Reserved");

    //Volume descriptor sequences
    if (!Main.Size)
        Main={0, 32*Sector_Size, 16*Sector_Size}; //Usual place
    Udf_Sequences.push_back(Main);
    if (Reserve.Size)
        Udf_Sequences.push_back(Reserve);
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_VolumeDescriptors()
{
    Element_Name("Volume Descriptor Sequence");

    //Parsing
    const int64u Size=Element_Size;
    bool IsEnd=false;
    while (!IsEnd && Element_Offset<Size)
    {
        const int64u End=std::min(Element_Offset+Sector_Size, Size);
        Element_Begin0();
        int16u Identifier;
        Get_Udf_Tag(Identifier);
        Element_Name1(Udf_Tag_Name(Identifier));
        Element_Size=End; //Descriptor only
        switch (Identifier)
        {
            case Udf::PrimaryVolumeDescriptor : Udf_VolumeDescriptors_Primary(); break;
            case Udf::PartitionDescriptor : Udf_VolumeDescriptors_Partition(); break;
            case Udf::LogicalVolumeDescriptor : Udf_VolumeDescriptors_LogicalVolume(); break;
            case Udf::TerminatingDescriptor : IsEnd=true; break;
            default: ;
        }
        Element_Size=Size;
        if (Element_Offset<End)
            Skip_XX(End-Element_Offset,                         "Padding");
        Element_Offset=End;
        Element_End0();
    }
    if (Element_Offset<Element_Size)
        Skip_XX(Element_Size-Element_Offset,                    "Padding");
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_VolumeDescriptors_Primary()
{
    //Parsing
    string VolumeIdentifier, ApplicationIdentifier, RecordingDate;
    int32u SequenceNumber;
    Get_L4 (SequenceNumber,                                     "Volume Descriptor Sequence Number");
    Skip_L4(                                                    "Primary Volume Descriptor Number");
    Get_Udf_DString(32, VolumeIdentifier,                       "Volume Identifier");
    Skip_L2(                                                    "Volume Sequence Number");
    Skip_L2(                                                    "Maximum Volume Sequence Number");
    Skip_L2(                                                    "Interchange Level");
    Skip_L2(                                                    "Maximum Interchange Level");
    Skip_L4(                                                    "Character Set List");
    Skip_L4(                                                    "Maximum Character Set List");
    Skip_Udf_DString(128,                                       "Volume Set Identifier");
    Skip_Udf_CharSpec(                                          "Descriptor Character Set");
    Skip_Udf_CharSpec(                                          "Explanatory Character Set");
    Skip_Udf_ExtentAD(                                          "Volume Abstract");
    Skip_Udf_ExtentAD(                                          "Volume Copyright Notice");
    Get_Udf_EntityID(ApplicationIdentifier,                     "Application Identifier");
    Get_Udf_TimeStamp(RecordingDate,                            "Recording Date and Time");
    Skip_Udf_EntityID(                                          "Implementation Identifier");
    Skip_XX(64,                                                 "Implementation Use");
    Skip_L4(                                                    "Predecessor Volume Descriptor Sequence Location");
    Skip_L2(                                                    "Flags");
    Skip_XX(22,                                                 "Reserved");

    FILLING_BEGIN();
        if (SequenceNumber<Udf_Primary_SequenceNumber)
            return; //Replaced by a previous one
        if (!ApplicationIdentifier.empty() && ApplicationIdentifier[0]=='*')
            ApplicationIdentifier.erase(0, 1); //Prefix of all UDF identifiers, not a part of the name
        Udf_Primary_SequenceNumber=SequenceNumber;
        Udf_VolumeIdentifier=Text_Trim(VolumeIdentifier);
        Udf_ApplicationIdentifier=Text_Trim(ApplicationIdentifier);
        Udf_RecordingDate=RecordingDate;
    FILLING_END();
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_VolumeDescriptors_Partition()
{
    //Parsing
    int32u SequenceNumber, Location, Length;
    int16u Number;
    Get_L4 (SequenceNumber,                                     "Volume Descriptor Sequence Number");
    Skip_L2(                                                    "Partition Flags");
    Get_L2 (Number,                                             "Partition Number");
    Skip_Udf_EntityID(                                          "Partition Contents");
    Skip_XX(128,                                                "Partition Contents Use");
    Skip_L4(                                                    "Access Type");
    Get_L4 (Location,                                           "Partition Starting Location"); Param_Info1("0x"+To_Text(Location*Sector_Size, 16));
    Get_L4 (Length,                                             "Partition Length"); Param_Info2(Length*Sector_Size, " bytes");
    Skip_Udf_EntityID(                                          "Implementation Identifier");
    Skip_XX(128,                                                "Implementation Use");
    Skip_XX(156,                                                "Reserved");

    FILLING_BEGIN();
        auto& Partition=Udf_Partitions[Number];
        if (SequenceNumber<Partition.SequenceNumber)
            return; //Replaced by a previous one
        Partition.SequenceNumber=SequenceNumber;
        Partition.Offset=Location*Sector_Size;
        Partition.Size=Length*Sector_Size;
    FILLING_END();
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_VolumeDescriptors_LogicalVolume()
{
    //Parsing
    string LogicalVolumeIdentifier;
    udf_position FileSet;
    int32u SequenceNumber, Block_Size, Maps_Count;
    Get_L4 (SequenceNumber,                                     "Volume Descriptor Sequence Number");
    Skip_Udf_CharSpec(                                          "Descriptor Character Set");
    Get_Udf_DString(128, LogicalVolumeIdentifier,               "Logical Volume Identifier");
    Get_L4 (Block_Size,                                         "Logical Block Size");
    Skip_Udf_EntityID(                                          "Domain Identifier");
    Get_Udf_LongAD(FileSet,                                     "Logical Volume Contents Use (File Set Descriptor)");
    Skip_L4(                                                    "Map Table Length");
    Get_L4 (Maps_Count,                                         "Number of Partition Maps");
    Skip_Udf_EntityID(                                          "Implementation Identifier");
    Skip_XX(128,                                                "Implementation Use");
    Skip_Udf_ExtentAD(                                          "Integrity Sequence Extent");
    std::vector<udf_map> Maps;
    while (Maps.size()<Maps_Count && Element_Size-Element_Offset>=6)
    {
        udf_map Map;
        int8u Type, Size;
        Element_Begin1("Partition Map");
        const int64u Begin=Element_Offset;
        Get_L1 (Type,                                           "Partition Map Type");
        Get_L1 (Size,                                           "Partition Map Length");
        if (Type==2 && Size==64)
        {
            string Identifier;
            Skip_L2(                                            "Reserved");
            Get_Udf_EntityID(Identifier,                        "Partition Type Identifier");
            Skip_L2(                                            "Volume Sequence Number");
            Get_L2 (Map.Partition,                              "Partition Number");
            if (Identifier=="*UDF Metadata Partition")
            {
                int32u Location, Location_Mirror;
                Get_L4 (Location,                               "Metadata File Location");
                Get_L4 (Location_Mirror,                        "Metadata Mirror File Location");
                Skip_L4(                                        "Metadata Bitmap File Location");
                Skip_L4(                                        "Allocation Unit Size");
                Skip_L2(                                        "Alignment Unit Size");
                Skip_L1(                                        "Flags");
                Map.IsMetadata=true;
                Map.Metadata_Files.push_back(Location);
                Map.Metadata_Files.push_back(Location_Mirror);
            }
        }
        else
        {
            Skip_L2(                                            "Volume Sequence Number");
            Get_L2 (Map.Partition,                              "Partition Number");
        }
        const int64u End=std::min(Begin+Size, Element_Size);
        if (Element_Offset<End)
            Skip_XX(End-Element_Offset,                         "Reserved");
        Element_End0();
        Maps.push_back(std::move(Map));
    }

    FILLING_BEGIN();
        if (SequenceNumber<Udf_LogicalVolume_SequenceNumber)
            return; //Replaced by a previous one
        Udf_LogicalVolume_SequenceNumber=SequenceNumber;
        Udf_LogicalVolumeIdentifier=Text_Trim(LogicalVolumeIdentifier);
        if (Block_Size!=Sector_Size)
            return; //Not on discs, not supported
        Udf_Maps=std::move(Maps);
        Udf_FileSet_Position=FileSet;
    FILLING_END();
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_FileSet()
{
    Element_Name("File Set Descriptor");

    //Parsing
    int16u Identifier;
    Get_Udf_Tag(Identifier);
    if (Identifier==Udf::FileSetDescriptor)
    {
        Skip_Udf_TimeStamp(                                     "Recording Date and Time");
        Skip_L2(                                                "Interchange Level");
        Skip_L2(                                                "Maximum Interchange Level");
        Skip_L4(                                                "Character Set List");
        Skip_L4(                                                "Maximum Character Set List");
        Skip_L4(                                                "File Set Number");
        Skip_L4(                                                "File Set Descriptor Number");
        Skip_Udf_CharSpec(                                      "Logical Volume Identifier Character Set");
        Skip_Udf_DString(128,                                   "Logical Volume Identifier");
        Skip_Udf_CharSpec(                                      "File Set Character Set");
        Skip_Udf_DString(32,                                    "File Set Identifier");
        Skip_Udf_DString(32,                                    "Copyright File Identifier");
        Skip_Udf_DString(32,                                    "Abstract File Identifier");
        Get_Udf_LongAD(Udf_RootDirectory,                       "Root Directory ICB");
        Skip_Udf_EntityID(                                      "Domain Identifier");
        Skip_Udf_LongAD(                                        "Next Extent");
        Skip_Udf_LongAD(                                        "System Stream Directory ICB");
    }
    Skip_XX(Element_Size-Element_Offset,                        "Reserved");
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_FileEntry()
{
    Element_Name("File Entry");

    //Parsing
    int32u ExtendedAttributes_Size, AllocationDescriptors_Size;
    int16u Identifier, Flags;
    Get_Udf_Tag(Identifier);
    const bool IsExtended=Identifier==Udf::ExtendedFileEntry;
    if (!IsExtended && Identifier!=Udf::FileEntry)
    {
        Skip_XX(Element_Size-Element_Offset,                    "Unknown");
        return;
    }
    Element_Begin1("ICB Tag");
    Skip_L4(                                                    "Prior Recorded Number of Direct Entries");
    Skip_L2(                                                    "Strategy Type");
    Skip_L2(                                                    "Strategy Parameter");
    Skip_L2(                                                    "Maximum Number of Entries");
    Skip_L1(                                                    "Reserved");
    Skip_L1(                                                    "File Type");
    Skip_L6(                                                    "Parent ICB Location");
    Get_L2 (Flags,                                              "Flags");
    Element_End0();
    Skip_L4(                                                    "Uid");
    Skip_L4(                                                    "Gid");
    Skip_L4(                                                    "Permissions");
    Skip_L2(                                                    "File Link Count");
    Skip_L1(                                                    "Record Format");
    Skip_L1(                                                    "Record Display Attributes");
    Skip_L4(                                                    "Record Length");
    Get_L8 (Read.Udf_Size,                                      "Information Length");
    if (IsExtended)
        Skip_L8(                                                "Object Size");
    Skip_L8(                                                    "Logical Blocks Recorded");
    Skip_Udf_TimeStamp(                                         "Access Date and Time");
    Skip_Udf_TimeStamp(                                         "Modification Date and Time");
    if (IsExtended)
        Skip_Udf_TimeStamp(                                     "Creation Date and Time");
    Skip_Udf_TimeStamp(                                         "Attribute Date and Time");
    Skip_L4(                                                    "Checkpoint");
    if (IsExtended)
        Skip_L4(                                                "Reserved");
    Skip_Udf_LongAD(                                            "Extended Attribute ICB");
    if (IsExtended)
        Skip_Udf_LongAD(                                        "Stream Directory ICB");
    Skip_Udf_EntityID(                                          "Implementation Identifier");
    Skip_L8(                                                    "Unique Id");
    Get_L4 (ExtendedAttributes_Size,                            "Length of Extended Attributes");
    Get_L4 (AllocationDescriptors_Size,                         "Length of Allocation Descriptors");
    const int64u ExtendedAttributes_End=std::min(Element_Offset+ExtendedAttributes_Size, Element_Size);
    if (Element_Offset<ExtendedAttributes_End)
        Skip_XX(ExtendedAttributes_End-Element_Offset,          "Extended Attributes");
    const int64u AllocationDescriptors_End=std::min(Element_Offset+AllocationDescriptors_Size, Element_Size);

    Read.Udf_AllocationDescriptor_Type=Flags&7;
    if (Read.Udf_AllocationDescriptor_Type==3)
    {
        //The content is here
        Extents_Add(Read.Udf_Extents, File_Offset+Buffer_Offset+Element_Offset, AllocationDescriptors_End-Element_Offset);
        Udf_FileEntry_End();
    }
    else
        Udf_AllocationDescriptors(AllocationDescriptors_End);
    if (Element_Offset<Element_Size)
        Skip_XX(Element_Size-Element_Offset,                    "Data");
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_AllocationExtent()
{
    Element_Name("Allocation Extent Descriptor");

    //Parsing
    int32u Size=0;
    int16u Identifier;
    Get_Udf_Tag(Identifier);
    if (Identifier==Udf::AllocationExtentDescriptor)
    {
        Skip_L4(                                                "Previous Allocation Extent Location");
        Get_L4 (Size,                                           "Length of Allocation Descriptors");
    }
    Udf_AllocationDescriptors(std::min(Element_Offset+Size, Element_Size));
    if (Element_Offset<Element_Size)
        Skip_XX(Element_Size-Element_Offset,                    "Data");
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_AllocationDescriptors(int64u End)
{
    const int8u Type=Read.Udf_AllocationDescriptor_Type;
    const int8u Size=Type?16:8;
    while (Type<=1 && Element_Offset+Size<=End)
    {
        udf_position Position;
        if (Type)
            Get_Udf_LongAD(Position,                            "Allocation Descriptor");
        else
        {
            Element_Begin1("Allocation Descriptor");
            Get_L4 (Position.Size,                              "Extent Length");
            Get_L4 (Position.Block,                             "Extent Position");
            Position.Map=Read.Udf_Map;
            Element_End0();
        }

        const int8u Extent_Type=(int8u)(Position.Size>>30);
        Position.Size&=0x3FFFFFFF;
        if (!Position.Size)
            break; //End of the list
        if (Extent_Type==3 && Read.Udf_AllocationExtent_Count<1024)
        {
            //The list continues in this extent
            request Request=std::move(Read);
            Read=request();
            Request.Part=Part_Udf_AllocationExtent;
            Request.Extents.clear();
            Request.Udf_AllocationExtent_Count++;
            if (Position.Size>Sector_Size)
                Position.Size=(int32u)Sector_Size;
            Udf_Extents_Add(Request.Extents, Position, Request.Udf_IsMetadata);
            Read_Add(std::move(Request));
            return;
        }
        if (Extent_Type)
            break; //Not recorded
        Udf_Extents_Add(Read.Udf_Extents, Position, Read.Udf_IsMetadata);
    }

    Udf_FileEntry_End();
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_Directory()
{
    Element_Name("Directory");

    //Parsing
    while (Element_Size-Element_Offset>=38)
    {
        string Name;
        udf_position Position;
        const int64u Begin=Element_Offset;
        int16u Identifier, ImplementationUse_Size;
        int8u Characteristics, Name_Size;
        bool IsDirectory, IsDeleted, IsParent;
        Element_Begin1("File Identifier Descriptor");
        Get_Udf_Tag(Identifier);
        if (Identifier!=Udf::FileIdentifierDescriptor)
        {
            Element_End0();
            break;
        }
        Skip_L2(                                                "File Version Number");
        Get_L1 (Characteristics,                                "File Characteristics");
            Skip_Flags(Characteristics, 0,                      "Hidden");
            Get_Flags (Characteristics, 1, IsDirectory,         "Directory");
            Get_Flags (Characteristics, 2, IsDeleted,           "Deleted");
            Get_Flags (Characteristics, 3, IsParent,            "Parent");
            Skip_Flags(Characteristics, 4,                      "Metadata");
        Get_L1 (Name_Size,                                      "Length of File Identifier");
        Get_Udf_LongAD(Position,                                "ICB");
        Get_L2 (ImplementationUse_Size,                         "Length of Implementation Use");
        if (ImplementationUse_Size)
            Skip_XX(ImplementationUse_Size,                     "Implementation Use");
        if (Name_Size)
            Get_Udf_Text(Name_Size, Name,                       "File Identifier");
        Element_Info1C((!Name.empty()), Name);
        const int64u End=std::min(Begin+(38+ImplementationUse_Size+Name_Size+3)/4*4, Element_Size);
        if (Element_Offset<End)
            Skip_XX(End-Element_Offset,                         "Padding");
        Element_Offset=End;
        Element_End0();

        if (Name.empty() || IsDeleted || IsParent)
            continue;
        if (IsDirectory)
            Name+='/';
        Udf_Files_Add(Read.Name+Name, Position);
    }
    if (Element_Offset<Element_Size)
        Skip_XX(Element_Size-Element_Offset,                    "Padding");
}

//***************************************************************************
// Elements - Files
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::FileSystem()
{
    //The structures are parsed when they are complete, or up to the last available extent
    if (Read_Content.empty() && Read.Extents.size()>1)
        Read_Content.reserve((size_t)(Read.Extents.back().Pos+Read.Extents.back().Size));
    if (Read.Extents.size()>1)
        Read_Content.append((const char*)Buffer+Buffer_Offset, (size_t)Element_Size);
    if (Read_Seek(Read.Pos+Element_Size))
    {
        Element_Name("Data to be continued");
        Skip_XX(Element_Size,                                   "Data");
        return;
    }

    //Buffer
    const auto Buffer_Save=Buffer;
    const auto Buffer_Offset_Save=Buffer_Offset;
    const auto Buffer_Size_Save=Buffer_Size;
    const auto Element_Size_Save=Element_Size;
    const auto File_Offset_Save=File_Offset;
    if (!Read_Content.empty())
    {
        Buffer=(const int8u*)Read_Content.data();
        Buffer_Offset=0;
        Buffer_Size=Read_Content.size();
        Element_Size=Buffer_Size;
        File_Offset=Read.Extents.front().Offset;
    }

    //Parsing
    Element_Info1C((!Read.Name.empty()), Read.Name);
    switch (Read.Part)
    {
        case Part_Directory : Directory(); break;
        case Part_Udf_Anchor : Udf_Anchor(); break;
        case Part_Udf_VolumeDescriptors : Udf_VolumeDescriptors(); break;
        case Part_Udf_FileSet : Udf_FileSet(); break;
        case Part_Udf_FileEntry : Udf_FileEntry(); break;
        case Part_Udf_AllocationExtent : Udf_AllocationExtent(); break;
        case Part_Udf_Directory : Udf_Directory(); break;
        default : ;
    }

    //Buffer
    if (!Read_Content.empty())
    {
        Buffer=Buffer_Save;
        Buffer_Offset=Buffer_Offset_Save;
        Buffer_Size=Buffer_Size_Save;
        Element_Size=Element_Size_Save;
        Element_Offset=Element_Size;
        File_Offset=File_Offset_Save;
    }

    Read_Next();
}

//---------------------------------------------------------------------------
void File_Iso9660::File()
{
    Element_Name("File");
    Element_Info1(Read.Name);

    //Parsing
    const auto MI_Status=Read.MI->Open_Buffer_Continue(Buffer+Buffer_Offset, (size_t)Element_Size);
    #if MEDIAINFO_TRACE
        if (Config_Trace_Level && !Read.IsStream)
            Element_Show_Add(Read.MI->Info);
    #endif //MEDIAINFO_TRACE

    //Next position in the file
    bool IsEnd=MI_Status[IsFinished] || (MI_Status[IsFilled] && Read.MI->Config.File_StopAfterFilled_Get());
    if (!IsEnd)
    {
        const int64u MI_GoTo=Read.MI->Open_Buffer_Continue_GoTo_Get();
        if (MI_GoTo==(int64u)-1)
            IsEnd=!Read_Seek(Read.Pos+Element_Size);
        else if (Read_Seek(MI_GoTo))
            Read.MI->Open_Buffer_Init((int64u)-1, MI_GoTo);
        else
            IsEnd=true;
    }
    if (IsEnd)
    {
        Read_File_End();
        Read_Next();
    }
}

//***************************************************************************
// Elements - ISO 9660 types
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::Get_DirectoryRecord(int8u Size, record& Record, const char* Name)
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //Parsing
    Element_Begin1(Name);
    const int64u End=Element_Offset+Size;
    int32u Location, Length;
    int8u ExtendedAttributeRecord_Size, FileID_Size;
    bool IsDirectory;
    Skip_L1(                                                    "Length of Directory Record");
    Get_L1 (ExtendedAttributeRecord_Size,                       "Extended Attribute Record Length");
    Get_D4 (Location,                                           "Location of Extent"); Param_Info1("0x"+To_Text(Location*(int64u)Logical_Block_Size, 16));
    Get_D4 (Length,                                             "Data Length");
    Skip_B7(                                                    "Recording Date and Time");
    Get_L1 (Record.Flags,                                       "File Flags");
        Get_Flags (Record.Flags, 1, IsDirectory,                "Directory");
        Skip_Flags(Record.Flags, 2,                             "Associated File");
        Skip_Flags(Record.Flags, 7,                             "Multi-Extent");
    Skip_L1(                                                    "File Unit Size");
    Skip_L1(                                                    "Interleave Gap Size");
    Skip_D2(                                                    "Volume Sequence Number");
    Get_L1 (FileID_Size,                                        "Length of File Identifier");
    if (IsDirectory && FileID_Size==1)
    {
        int8u Probe;
        Peek_L1(Probe);
        if (Probe<=1)
        {
            Skip_L1(                                            "File Identifier");
            Element_Info1("(Root)");
            Element_Info1(Probe);
            FileID_Size=0;
        }
    }
    if (FileID_Size>End-Element_Offset)
    {
        Trusted_IsNot("Length of File Identifier not valid");
        FileID_Size=0;
    }
    if (FileID_Size)
    {
        bool IsUnicode=false;
        for (size_t i=0; i<FileID_Size; i++)
        {
            auto Value=Buffer[Buffer_Offset+(size_t)Element_Offset+i];
            if (!Value || Value>=0x80)
                IsUnicode=true;
        }
        if (IsUnicode && !(FileID_Size&1))
            Get_UTF16B(FileID_Size, Record.Name,                "File Identifier");
        else
            Get_ISO_8859_1(FileID_Size, Record.Name,            "File Identifier");
        Element_Info1(Record.Name);
        if (!Record.Name.empty())
        {
            size_t i=Record.Name.size()-1;
            for (; i; i--)
            {
                auto Value=Record.Name[i];
                if (Value<'0' || Value>'9')
                    break;
            }
            if (i && i<Record.Name.size()-1 && Record.Name[i]==';')
                Record.Name.resize(i); // Remove version
        }
    }
    if (Element_Offset<End)
        Skip_XX(End-Element_Offset,                             "Padding");
    Element_End0();

    Record.Extent.Pos=0;
    Record.Extent.Offset=(Location+(int64u)ExtendedAttributeRecord_Size)*Logical_Block_Size;
    Record.Extent.Size=Length;
}

//---------------------------------------------------------------------------
void File_Iso9660::Get_DateTime(string& Value, const char* Name)
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //Parsing
    Element_Begin1(Name);
    string YY, MM, DD, hh, mm, ss, ds;
    int8u oo;
    Get_Local(4, YY,                                            "Year");
    Get_Local(2, MM,                                            "Month");
    Get_Local(2, DD,                                            "Day");
    Get_Local(2, hh,                                            "Hour");
    Get_Local(2, mm,                                            "Minute");
    Get_Local(2, ss,                                            "Second");
    Get_Local(2, ds,                                            "Hundredths");
    Get_B1(oo,                                                  "Offset (1/4)");
    if (!YY.empty() && YY[0]!='0')
    {
        Value=YY+'-'+MM+'-'+DD+' '+hh+':'+mm+':'+ss+'.'+ds+TimeZone_Text((int8s)oo*15);
        Element_Info1(Value);
    }
    Element_End0();
}

//***************************************************************************
// Elements - UDF types
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::Get_Udf_Tag(int16u& Identifier) //0 if the tag is not valid
{
    //Integrity
    int8u Checksum_Computed=0;
    if (Element_Size-Element_Offset>=16)
        for (size_t i=0; i<16; i++)
            if (i!=4)
                Checksum_Computed+=Buffer[Buffer_Offset+(size_t)Element_Offset+i];

    //Parsing
    int8u Checksum;
    Element_Begin1("Descriptor Tag");
    Get_L2 (Identifier,                                         "Tag Identifier"); Param_Info1(Udf_Tag_Name(Identifier));
    Skip_L2(                                                    "Descriptor Version");
    Get_L1 (Checksum,                                           "Tag Checksum"); Param_Info1(Checksum==Checksum_Computed?"OK":"NOK");
    Skip_L1(                                                    "Reserved");
    Skip_L2(                                                    "Tag Serial Number");
    Skip_L2(                                                    "Descriptor CRC");
    Skip_L2(                                                    "Descriptor CRC Length");
    Skip_L4(                                                    "Tag Location");
    Element_End0();

    if (Checksum!=Checksum_Computed)
        Identifier=0;
}

//---------------------------------------------------------------------------
void File_Iso9660::Get_Udf_Text(int64u Size, string& Value, const char* Name) //OSTA Compressed Unicode
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //Parsing
    int8u CompressionID;
    Get_L1 (CompressionID,                                      "Compression ID");
    Size--;
    if (!Size)
        return;
    switch (CompressionID)
    {
        case  8 : Get_ISO_8859_1(Size, Value,                   Name); break;
        case 16 : Get_UTF16B(Size, Value,                       Name); break;
        default : Skip_XX(Size,                                 Name);
    }
}

//---------------------------------------------------------------------------
void File_Iso9660::Get_Udf_DString(int64u Size, string& Value, const char* Name) //Text in a field having a fixed size
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //The last byte is the size of the text
    int8u Value_Size=0;
    if (Element_Size-Element_Offset>=Size)
        Value_Size=Buffer[Buffer_Offset+(size_t)(Element_Offset+Size-1)];
    if (Value_Size>=Size)
        Value_Size=(int8u)(Size-1);

    //Parsing
    Element_Begin1(Name);
    if (Value_Size)
        Get_Udf_Text(Value_Size, Value,                         "Text");
    if (Size-1-Value_Size)
        Skip_XX(Size-1-Value_Size,                              "Padding");
    Skip_L1(                                                    "Length");
    Element_Info1C((!Value.empty()), Value);
    Element_End0();
}

//---------------------------------------------------------------------------
void File_Iso9660::Get_Udf_EntityID(string& Value, const char* Name)
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //Parsing
    Element_Begin1(Name);
    Skip_L1(                                                    "Flags");
    Get_ISO_8859_1(23, Value,                                   "Identifier");
    Skip_XX(8,                                                  "Identifier Suffix");
    Element_Info1C((!Value.empty()), Value);
    Element_End0();
}

//---------------------------------------------------------------------------
void File_Iso9660::Skip_Udf_CharSpec(const char* Name)
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //Parsing
    Element_Begin1(Name);
    Skip_L1(                                                    "Character Set Type");
    Skip_Local(63,                                              "Character Set Information");
    Element_End0();
}

//---------------------------------------------------------------------------
void File_Iso9660::Get_Udf_TimeStamp(string& Value, const char* Name)
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //Parsing
    Element_Begin1(Name);
    int16u TypeAndTimeZone, YY;
    int8u MM, DD, hh, mm, ss, ds;
    Get_L2 (TypeAndTimeZone,                                    "Type and Time Zone");
    Get_L2 (YY,                                                 "Year");
    Get_L1 (MM,                                                 "Month");
    Get_L1 (DD,                                                 "Day");
    Get_L1 (hh,                                                 "Hour");
    Get_L1 (mm,                                                 "Minute");
    Get_L1 (ss,                                                 "Second");
    Get_L1 (ds,                                                 "Centiseconds");
    Skip_L1(                                                    "Hundreds of Microseconds");
    Skip_L1(                                                    "Microseconds");
    if (YY && YY<10000 && MM && MM<=12 && DD && DD<=31 && hh<24 && mm<60 && ss<=60 && ds<100)
    {
        Value=To_Text_Digits(YY, 4)+'-'+To_Text_Digits(MM, 2)+'-'+To_Text_Digits(DD, 2)+' '+To_Text_Digits(hh, 2)+':'+To_Text_Digits(mm, 2)+':'+To_Text_Digits(ss, 2)+'.'+To_Text_Digits(ds, 2);
        int16s TimeZone=TypeAndTimeZone&0x0FFF; //Minutes, signed 12-bit value
        if (TimeZone&0x0800)
            TimeZone-=0x1000;
        if (TimeZone>=-1440 && TimeZone<=1440) //Else not specified
            Value+=TimeZone_Text(TimeZone);
        Element_Info1(Value);
    }
    Element_End0();
}

//---------------------------------------------------------------------------
void File_Iso9660::Get_Udf_ExtentAD(extent& Value, const char* Name)
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //Parsing
    Element_Begin1(Name);
    int32u Length, Location;
    Get_L4 (Length,                                             "Extent Length");
    Get_L4 (Location,                                           "Extent Location"); Param_Info1("0x"+To_Text(Location*Sector_Size, 16));
    Element_End0();

    Value.Pos=0;
    Value.Offset=Location*Sector_Size;
    Value.Size=Length;
}

//---------------------------------------------------------------------------
void File_Iso9660::Get_Udf_LongAD(udf_position& Value, const char* Name)
{
    #if !MEDIAINFO_TRACE
        (void)Name;
    #endif //MEDIAINFO_TRACE

    //Parsing
    Element_Begin1(Name);
    Get_L4 (Value.Size,                                         "Extent Length");
    Get_L4 (Value.Block,                                        "Extent Location (Logical Block Number)");
    Get_L2 (Value.Map,                                          "Extent Location (Partition Reference Number)");
    Skip_L6(                                                    "Implementation Use");
    Element_End0();
}

//***************************************************************************
// Helpers - Reading
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::Read_Add(request&& Request)
{
    if (Request.Part!=Part_File)
        Extents_Resize(Request.Extents, Buffer_MaximumSize); //Parsed in one time

    Request.Pos=0;
    const int64u Offset=Request.Extents.empty()?0:Request.Extents.front().Offset;
    Reads.insert(std::make_pair(Offset, std::move(Request)));
}

//---------------------------------------------------------------------------
void File_Iso9660::Read_Next()
{
    Read_Content.clear();
    for (;;)
    {
        Read=request();
        while (Reads.empty())
            if (!Phase_Next())
            {
                ForceFinish();
                return;
            }

        //The next one in the image, or the one which is before in the buffer
        auto Next=Reads.lower_bound(File_Offset);
        if (Next==Reads.end())
            Next=Reads.begin();
        Read=std::move(Next->second);
        Reads.erase(Next);
        if (!Read_Seek(0))
            continue; //Not available
        if (Read.Part==Part_File)
        {
            Read.MI=Parser.front()->Disc_File_Begin(Read.Name);
            Read.MI->Open_Buffer_Init(Read.Extents.back().Pos+Read.Extents.back().Size);
        }
        return;
    }
}

//---------------------------------------------------------------------------
bool File_Iso9660::Read_Seek(int64u Pos)
{
    const auto Extent=Extents_Find(Read.Extents, Pos);
    if (Extent==Read.Extents.end())
        return false;
    const int64u Offset=Extent->Offset+(Pos-Extent->Pos);
    if (Offset>=File_Size || (Offset<File_Offset && !Read_CanGoBack()))
        return false;

    Read.Pos=Pos;
    Read_Offset=Offset;
    Read_Size=std::min(Extent->Size-(Pos-Extent->Pos), File_Size-Offset);
    return true;
}

//---------------------------------------------------------------------------
void File_Iso9660::Read_File_End()
{
    if (!Read.MI)
        return;

    Read.MI->Open_Buffer_Finalize();
    Read.MI=nullptr; //The parser of the content can delete it
    Parser.front()->Disc_File_End(Read.Name);
    Parser_Requests();
}

//---------------------------------------------------------------------------
bool File_Iso9660::Read_CanJump() const
{
    return !IsSub && (Config->File_IsSeekable_Get() || Config->File_IsForwardOnly);
}

//---------------------------------------------------------------------------
bool File_Iso9660::Read_CanGoBack() const //Before the buffer
{
    return !IsSub && Config->File_IsSeekable_Get();
}

//---------------------------------------------------------------------------
bool File_Iso9660::Phase_Next()
{
    switch (Phase)
    {
        case Phase_VolumeDescriptors:
            Udf_Offset=Read_Offset;
            if (RootDirectory.empty())
                return Udf_Begin();
            Parser_Begin();
            return true;
        case Phase_Udf:
            if (Udf_Next())
                return true;
            break;
        case Phase_Directories:
            if (Parser_Select())
            {
                if (!IsUdf && Udf_IsPresent && Parser.front()->Disc_IsUdf)
                {
                    Iso9660_Parser=std::move(Parser.front());
                    Iso9660_Files=std::move(Files);
                    return Udf_Begin();
                }
                Phase=Phase_Files;
                Parser_Requests();
                return true;
            }
            if (!IsUdf && Udf_Begin())
                return true;
            break;
        case Phase_Files:
            Parser.front()->Disc_Continue();
            Parser_Requests();
            return !Reads.empty();
    }

    //No known content with UDF, but maybe with ISO 9660
    if (!Iso9660_Parser)
        return false;
    Parser.clear();
    Parser.push_back(std::move(Iso9660_Parser));
    Files=std::move(Iso9660_Files);
    IsUdf=false;
    Phase=Phase_Files;
    Parser_Requests();
    return true;
}

//***************************************************************************
// Helpers - Files
//***************************************************************************

//---------------------------------------------------------------------------
bool File_Iso9660::Files_IsNeeded(const string& Name) const
{
    if (Name.empty())
        return true; //Root directory
    for (const auto& Candidate : Parser)
        if (Candidate->Disc_IsNeeded(Name))
            return true;
    return false;
}

//---------------------------------------------------------------------------
void File_Iso9660::Files_Add(const string& Name, extents&& Extents)
{
    const auto File=Files.insert(std::make_pair(Name, std::move(Extents)));
    if (!File.second || !Name_IsDirectory(Name) || !Files_IsNeeded(Name))
        return;

    request Request;
    Request.Part=Part_Directory;
    Request.Name=Name;
    Request.Extents=File.first->second;
    Read_Add(std::move(Request));
}

//---------------------------------------------------------------------------
void File_Iso9660::Extents_Add(extents& Extents, int64u Offset, int64u Size)
{
    if (!Size)
        return;
    if (!Extents.empty() && Extents.back().Offset+Extents.back().Size==Offset)
    {
        Extents.back().Size+=Size;
        return;
    }
    const int64u Pos=Extents.empty()?0:(Extents.back().Pos+Extents.back().Size);
    Extents.push_back({Pos, Offset, Size});
}

//---------------------------------------------------------------------------
void File_Iso9660::Extents_Resize(extents& Extents, int64u Size)
{
    while (!Extents.empty() && Extents.back().Pos>=Size)
        Extents.pop_back();
    if (!Extents.empty())
        Extents.back().Size=std::min(Extents.back().Size, Size-Extents.back().Pos);
}

//---------------------------------------------------------------------------
File_Iso9660::extents::const_iterator File_Iso9660::Extents_Find(const extents& Extents, int64u Pos)
{
    auto Extent=std::upper_bound(Extents.begin(), Extents.end(), Pos, [](int64u Value, const extent& Item) {return Value<Item.Pos;});
    if (Extent==Extents.begin())
        return Extents.end();
    --Extent;
    return Pos-Extent->Pos<Extent->Size?Extent:Extents.end();
}

//***************************************************************************
// Helpers - UDF
//***************************************************************************

//---------------------------------------------------------------------------
bool File_Iso9660::Udf_Begin()
{
    if (!Udf_IsPresent)
        return false;
    Udf_IsPresent=false;
    IsUdf=true;
    Phase=Phase_Udf;

    //The volume descriptors are usually between the volume recognition sequence and the anchor, they are kept in the buffer because it is not always possible to go back
    if (Udf_Offset>Udf_Anchor_Offset)
        Udf_Offset=Udf_Anchor_Offset;
    request Request;
    Request.Part=Part_Udf_Anchor;
    Extents_Add(Request.Extents, Udf_Offset, Udf_Anchor_Offset+Sector_Size-Udf_Offset);
    Read_Add(std::move(Request));
    return true;
}

//---------------------------------------------------------------------------
bool File_Iso9660::Udf_Next()
{
    request Request;

    //Volume descriptors
    if (Udf_Maps.empty() || Udf_Partitions.empty())
    {
        if (Udf_Sequences.empty())
            return false;
        Request.Part=Part_Udf_VolumeDescriptors;
        Extents_Add(Request.Extents, Udf_Sequences.front().Offset, Udf_Sequences.front().Size);
        Udf_Sequences.erase(Udf_Sequences.begin());
        Read_Add(std::move(Request));
        return true;
    }

    //Metadata partitions
    for (auto& Map : Udf_Maps)
        if (Map.Metadata.empty() && !Map.Metadata_Files.empty())
        {
            Request.Part=Part_Udf_FileEntry;
            Request.Udf_Map=(int16u)(&Map-&Udf_Maps.front());
            Request.Udf_IsMetadata=true;
            Udf_Extents_Add(Request.Extents, {(int32u)Sector_Size, Map.Metadata_Files.front(), Request.Udf_Map}, true);
            Map.Metadata_Files.erase(Map.Metadata_Files.begin());
            Read_Add(std::move(Request));
            return true;
        }

    //File set
    if (Udf_FileSet_Position.Size)
    {
        Request.Part=Part_Udf_FileSet;
        if (!Read_CanGoBack())
            Udf_FileSet_Position.Size=(int32u)Buffer_MaximumSize; //The other structures and the small files are usually after it, they are kept in the buffer
        Udf_Extents_Add(Request.Extents, Udf_FileSet_Position);
        Udf_FileSet_Position.Size=0;
        Read_Add(std::move(Request));
        return true;
    }

    //Directories
    if (!Udf_RootDirectory.Size)
        return false;
    Parser_Begin();
    return true;
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_Files_Add(const string& Name, const udf_position& Position)
{
    if (!Files.insert(std::make_pair(Name, extents())).second || !Files_IsNeeded(Name))
        return;

    //Location of the content. Also for the files, in advance, because it is not always possible to go back when they are requested
    request Request;
    Request.Part=Part_Udf_FileEntry;
    Request.Name=Name;
    Request.Udf_Map=Position.Map;
    Udf_Extents_Add(Request.Extents, Position);
    Read_Add(std::move(Request));
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_Extents_Add(extents& Extents, const udf_position& Position, bool IsMetadata)
{
    if (Position.Map>=Udf_Maps.size())
        return;
    const auto& Map=Udf_Maps[Position.Map];
    int64u Offset=Position.Block*Sector_Size;
    int64u Size=Position.Size;

    //In the partition
    if (!Map.IsMetadata || IsMetadata)
    {
        const auto Partition=Udf_Partitions.find(Map.Partition);
        if (Partition!=Udf_Partitions.end() && Offset<Partition->second.Size)
            Extents_Add(Extents, Partition->second.Offset+Offset, std::min(Size, Partition->second.Size-Offset));
        return;
    }

    //In the metadata file, which may be in several extents
    for (auto Extent=Extents_Find(Map.Metadata, Offset); Size && Extent!=Map.Metadata.end(); ++Extent)
    {
        const int64u Extent_Offset=Offset-Extent->Pos;
        const int64u Extent_Size=std::min(Size, Extent->Size-Extent_Offset);
        Extents_Add(Extents, Extent->Offset+Extent_Offset, Extent_Size);
        Offset+=Extent_Size;
        Size-=Extent_Size;
    }
}

//---------------------------------------------------------------------------
void File_Iso9660::Udf_FileEntry_End()
{
    Extents_Resize(Read.Udf_Extents, Read.Udf_Size);

    if (Read.Udf_IsMetadata)
        Udf_Maps[Read.Udf_Map].Metadata=std::move(Read.Udf_Extents);
    else if (!Name_IsDirectory(Read.Name))
        Files[Read.Name]=std::move(Read.Udf_Extents);
    else
    {
        request Request;
        Request.Part=Part_Udf_Directory;
        Request.Name=Read.Name;
        Request.Extents=std::move(Read.Udf_Extents);
        Read_Add(std::move(Request));
    }
}

//***************************************************************************
// Helpers - Parser of the content
//***************************************************************************

//---------------------------------------------------------------------------
void File_Iso9660::Parser_Begin()
{
    Parser.clear();
    #if defined(MEDIAINFO_DVDV_YES)
        Parser.emplace_back(new File_Dvdv);
    #endif
    #if defined(MEDIAINFO_BDMV_YES)
        Parser.emplace_back(new File_Bdmv);
    #endif
    for (auto& Candidate : Parser)
    {
        //It fills directly the streams of the image
        #if MEDIAINFO_TRACE
            Candidate->Init(Config, Details, Stream, Stream_More);
        #else //MEDIAINFO_TRACE
            Candidate->Init(Config, Stream, Stream_More);
        #endif //MEDIAINFO_TRACE
        Candidate->IsSub=IsSub;
    }

    Phase=Phase_Directories;
    Files.clear();
    if (IsUdf)
        Udf_Files_Add(string(), Udf_RootDirectory);
    else
        Files_Add(string(), std::move(RootDirectory));
}

//---------------------------------------------------------------------------
bool File_Iso9660::Parser_Select()
{
    std::set<string> Names;
    for (const auto& File : Files)
        Names.insert(File.first);
    for (auto& Candidate : Parser)
    {
        Candidate->Disc_Names=Names;
        if (Candidate->Disc_Begin())
        {
            std::unique_ptr<File__Disc> Selected=std::move(Candidate);
            Parser.clear();
            Parser.push_back(std::move(Selected));
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------------------------
void File_Iso9660::Parser_Requests()
{
    auto& Requests=Parser.front()->Disc_Requests;
    for (const auto& Item : Requests)
    {
        request Request;
        Request.Part=Part_File;
        Request.Name=Item.Name;
        Request.Extents=Files[Item.Name];
        Request.IsStream=Item.IsStream;
        Read_Add(std::move(Request));
    }
    Requests.clear();
}

} //NameSpace

#endif //MEDIAINFO_ISO9660_YES
