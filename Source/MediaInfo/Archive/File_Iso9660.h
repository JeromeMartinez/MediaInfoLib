/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Information about Iso9660 files
//
// The file systems of a disc image (ISO 9660, UDF) are parsed here, the
// content (DVD Video, Blu-ray...) is parsed by the File__Disc parser which
// recognizes it
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#ifndef MediaInfo_File_Iso9660H
#define MediaInfo_File_Iso9660H
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "MediaInfo/File__Disc.h"
//---------------------------------------------------------------------------

namespace MediaInfoLib
{

//***************************************************************************
// Class File_Iso9660
//***************************************************************************

class File_Iso9660 : public File__Analyze
{
private :
    //Location of a content (file, directory...)
    struct extent
    {
        int64u Pos; //In the content
        int64u Offset; //In the image
        int64u Size;
    };
    typedef std::vector<extent> extents; //By order of position, no hole between them
    struct udf_position
    {
        int32u Size;
        int32u Block;
        int16u Map; //Index of the partition map
    };
    typedef std::map<std::string, extents> files; //Key is the complete name, with "/" at the end for a directory. The location is empty if it is not known

    //Parts of the image to read
    enum part
    {
        Part_None,
        Part_VolumeDescriptor,
        Part_Directory,
        Part_Udf_Anchor,
        Part_Udf_VolumeDescriptors,
        Part_Udf_FileSet,
        Part_Udf_FileEntry,
        Part_Udf_AllocationExtent,
        Part_Udf_Directory,
        Part_File,
    };
    struct request
    {
        part                Part=Part_None;
        std::string         Name; //Complete name of the file, or of the directory with "/" at the end
        extents             Extents;
        int64u              Pos=0; //Current position in the content

        //File
        MediaInfo_Internal* MI=nullptr; //When it is the current one
        bool                IsStream=false; //Audio and video data

        //UDF file entry, up to the end of its allocation descriptors
        extents             Udf_Extents; //Location of the content described by this file entry
        int64u              Udf_Size=0; //Size of this content
        size_t              Udf_AllocationExtent_Count=0;
        int16u              Udf_Map=0; //Partition of this file entry
        int8u               Udf_AllocationDescriptor_Type=0;
        bool                Udf_IsMetadata=false; //The content is this metadata partition
    };

    //Streams management
    void Streams_Accept();
    void Streams_Finish();

    //Buffer - File header
    void FileHeader_Parse();

    //Buffer - Per element
    bool Header_Begin();
    void Header_Parse();
    void Data_Parse();

    //Elements - ISO 9660
    void VolumeDescriptor();
    void VolumeDescriptor_Primary();
    void Directory();

    //Elements - UDF
    void Udf_Anchor();
    void Udf_VolumeDescriptors();
    void Udf_VolumeDescriptors_Primary();
    void Udf_VolumeDescriptors_Partition();
    void Udf_VolumeDescriptors_LogicalVolume();
    void Udf_FileSet();
    void Udf_FileEntry();
    void Udf_AllocationExtent();
    void Udf_AllocationDescriptors(int64u End);
    void Udf_Directory();

    //Elements - Files
    void FileSystem();
    void File();

    //Elements - ISO 9660 types
    struct record
    {
        std::string Name;
        extent      Extent;
        int8u       Flags;
    };
    void Get_DirectoryRecord(int8u Size, record& Record, const char* Name);
    void Get_DateTime(std::string& Value, const char* Name);
    void Skip_DateTime(const char* Name) { std::string Value; Get_DateTime(Value, Name); }

    //Elements - UDF types
    void Get_Udf_Tag(int16u& Identifier);
    void Get_Udf_Text(int64u Size, std::string& Value, const char* Name);
    void Get_Udf_DString(int64u Size, std::string& Value, const char* Name);
    void Skip_Udf_DString(int64u Size, const char* Name) { std::string Value; Get_Udf_DString(Size, Value, Name); }
    void Get_Udf_EntityID(std::string& Value, const char* Name);
    void Skip_Udf_EntityID(const char* Name) { std::string Value; Get_Udf_EntityID(Value, Name); }
    void Skip_Udf_CharSpec(const char* Name);
    void Get_Udf_TimeStamp(std::string& Value, const char* Name);
    void Skip_Udf_TimeStamp(const char* Name) { std::string Value; Get_Udf_TimeStamp(Value, Name); }
    void Get_Udf_ExtentAD(extent& Value, const char* Name);
    void Skip_Udf_ExtentAD(const char* Name) { extent Value; Get_Udf_ExtentAD(Value, Name); }
    void Get_Udf_LongAD(udf_position& Value, const char* Name);
    void Skip_Udf_LongAD(const char* Name) { udf_position Value; Get_Udf_LongAD(Value, Name); }

    //Helpers - Reading
    void Read_Add(request&& Request);
    void Read_Next();
    bool Read_Seek(int64u Pos); //false if this position in the current content is not available
    void Read_File_End();
    bool Read_CanJump() const;
    bool Read_CanGoBack() const;
    bool Phase_Next(); //false if there is nothing more to read

    //Helpers - Files
    bool Files_IsNeeded(const std::string& Name) const;
    void Files_Add(const std::string& Name, extents&& Extents);
    static void Extents_Add(extents& Extents, int64u Offset, int64u Size);
    static void Extents_Resize(extents& Extents, int64u Size);
    static extents::const_iterator Extents_Find(const extents& Extents, int64u Pos);

    //Helpers - UDF
    bool Udf_Begin();
    bool Udf_Next();
    void Udf_Files_Add(const std::string& Name, const udf_position& Position);
    void Udf_Extents_Add(extents& Extents, const udf_position& Position, bool IsMetadata=false);
    void Udf_FileEntry_End();

    //Helpers - Parser of the content
    void Parser_Begin();
    bool Parser_Select();
    void Parser_Requests();

    //Temp - Parser of the content
    std::vector<std::unique_ptr<File__Disc> > Parser; //Candidates, then only the one which recognizes the content
    files                           Files;
    std::unique_ptr<File__Disc>     Iso9660_Parser; //When the UDF file system is preferred, in case of it is not usable
    files                           Iso9660_Files;

    //Temp - Reading
    enum phase
    {
        Phase_VolumeDescriptors,
        Phase_Udf,
        Phase_Directories,
        Phase_Files,
    };
    phase                           Phase=Phase_VolumeDescriptors;
    std::multimap<int64u, request>  Reads; //Key is the offset in the image, the next one in the image is read first
    request                         Read; //The current one
    std::string                     Read_Content; //Of the current one, when it is in several extents
    int64u                          Read_Offset=0; //Next offset to parse
    int64u                          Read_Size=0; //From this offset up to the end of the extent
    #if MEDIAINFO_TRACE
        bool                        Trace_Activated_Save=false;
    #endif //MEDIAINFO_TRACE

    //Temp - File system
    bool                            IsIso13346=false; //Else ISO 9660, maybe with an UDF file system too
    bool                            IsUdf=false; //File system of the files

    //Temp - ISO 9660
    extents                         RootDirectory;
    int16u                          Logical_Block_Size=2048;

    //Temp - UDF
    struct udf_partition
    {
        int64u              Offset;
        int64u              Size;
        int32u              SequenceNumber;
    };
    struct udf_map
    {
        int16u              Partition=0; //Number of the partition
        bool                IsMetadata=false; //This is the content of a file in the partition
        std::vector<int32u> Metadata_Files; //Blocks of the file entries of this file and of its mirror, when not yet tried
        extents             Metadata; //Location of the content of this file
    };
    std::map<int16u, udf_partition> Udf_Partitions; //Key is the number of the partition
    std::vector<udf_map>            Udf_Maps;
    extents                         Udf_Sequences; //Volume descriptor sequences not yet tried
    udf_position                    Udf_FileSet_Position={}; //When not yet tried
    udf_position                    Udf_RootDirectory={};
    int64u                          Udf_Offset=0; //End of the volume recognition sequence
    int32u                          Udf_Primary_SequenceNumber=0;
    int32u                          Udf_LogicalVolume_SequenceNumber=0;
    std::string                     Udf_LogicalVolumeIdentifier;
    std::string                     Udf_VolumeIdentifier;
    std::string                     Udf_ApplicationIdentifier;
    std::string                     Udf_RecordingDate;
    bool                            Udf_IsPresent=false; //And not yet tried
};

} //NameSpace

#endif
