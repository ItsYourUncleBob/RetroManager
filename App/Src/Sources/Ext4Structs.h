#pragma once

#include <bit>
#include <cstdint>

namespace RetroManager
{

// On-disk ext4 structures (little-endian, packed), from the old Ext4Structs.h. Names mirror the Linux kernel's fs/ext4/ext4.h and
// the kernel documentation "ext4 Data Structures and Algorithms" so that they can be compared. They are filled with memcpy from a
// byte buffer, never by casting a pointer into the buffer.
static_assert(std::endian::native == std::endian::little, "the ext4 structures are read as little-endian by memcpy");

#pragma pack(push, 1)

struct Ext4SuperBlock
{
    std::uint32_t s_inodes_count;
    std::uint32_t s_blocks_count_lo;
    std::uint32_t s_r_blocks_count_lo;
    std::uint32_t s_free_blocks_count_lo;
    std::uint32_t s_free_inodes_count;
    std::uint32_t s_first_data_block;
    std::uint32_t s_log_block_size; // block size = 1024 << s_log_block_size
    std::uint32_t s_log_cluster_size;
    std::uint32_t s_blocks_per_group;
    std::uint32_t s_clusters_per_group;
    std::uint32_t s_inodes_per_group;
    std::uint32_t s_mtime;
    std::uint32_t s_wtime;
    std::uint16_t s_mnt_count;
    std::uint16_t s_max_mnt_count;
    std::uint16_t s_magic; // 0xEF53
    std::uint16_t s_state;
    std::uint16_t s_errors;
    std::uint16_t s_minor_rev_level;
    std::uint32_t s_lastcheck;
    std::uint32_t s_checkinterval;
    std::uint32_t s_creator_os;
    std::uint32_t s_rev_level;
    std::uint16_t s_def_resuid;
    std::uint16_t s_def_resgid;
    // Dynamic revision (s_rev_level >= 1) fields.
    std::uint32_t s_first_ino;
    std::uint16_t s_inode_size;
    std::uint16_t s_block_group_nr;
    std::uint32_t s_feature_compat;
    std::uint32_t s_feature_incompat;
    std::uint32_t s_feature_ro_compat;
    std::uint8_t s_uuid[16];
    char s_volume_name[16];
    char s_last_mounted[64];
    std::uint32_t s_algorithm_usage_bitmap;
    std::uint8_t s_prealloc_blocks;
    std::uint8_t s_prealloc_dir_blocks;
    std::uint16_t s_reserved_gdt_blocks;
    std::uint8_t s_journal_uuid[16];
    std::uint32_t s_journal_inum;
    std::uint32_t s_journal_dev;
    std::uint32_t s_last_orphan;
    std::uint32_t s_hash_seed[4];
    std::uint8_t s_def_hash_version;
    std::uint8_t s_jnl_backup_type;
    std::uint16_t s_desc_size; // group descriptor size when the 64bit feature is set
    std::uint32_t s_default_mount_opts;
    std::uint32_t s_first_meta_bg;
    std::uint32_t s_mkfs_time;
    std::uint32_t s_jnl_blocks[17];
    std::uint32_t s_blocks_count_hi;
    std::uint32_t s_r_blocks_count_hi;
    std::uint32_t s_free_blocks_count_hi;
    std::uint16_t s_min_extra_isize;
    std::uint16_t s_want_extra_isize;
    std::uint32_t s_flags;
    std::uint16_t s_raid_stride;
    std::uint16_t s_mmp_update_interval;
    std::uint64_t s_mmp_block;
    std::uint32_t s_raid_stripe_width;
    std::uint8_t s_log_groups_per_flex;
    std::uint8_t s_checksum_type;
    std::uint16_t s_reserved_pad;
    std::uint64_t s_kbytes_written;
    std::uint32_t s_snapshot_inum;
    std::uint32_t s_snapshot_id;
    std::uint64_t s_snapshot_r_blocks_count;
    std::uint32_t s_snapshot_list;
    std::uint32_t s_error_count;
    std::uint32_t s_first_error_time;
    std::uint32_t s_first_error_ino;
    std::uint64_t s_first_error_block;
    std::uint8_t s_first_error_func[32];
    std::uint32_t s_first_error_line;
    std::uint32_t s_last_error_time;
    std::uint32_t s_last_error_ino;
    std::uint32_t s_last_error_line;
    std::uint64_t s_last_error_block;
    std::uint8_t s_last_error_func[32];
    std::uint8_t s_mount_opts[64];
    std::uint32_t s_usr_quota_inum;
    std::uint32_t s_grp_quota_inum;
    std::uint32_t s_overhead_clusters;
    std::uint32_t s_backup_bgs[2];
    std::uint8_t s_encrypt_algos[4];
    std::uint8_t s_encrypt_pw_salt[16];
    std::uint32_t s_lpf_ino;
    std::uint32_t s_prj_quota_inum;
    std::uint32_t s_checksum_seed;
    std::uint8_t s_wtime_hi;
    std::uint8_t s_mtime_hi;
    std::uint8_t s_mkfs_time_hi;
    std::uint8_t s_lastcheck_hi;
    std::uint8_t s_first_error_time_hi;
    std::uint8_t s_last_error_time_hi;
    std::uint8_t s_pad[2];
    std::uint16_t s_encoding;
    std::uint16_t s_encoding_flags;
    std::uint32_t s_orphan_file_inum;
    std::uint32_t s_reserved[94];
    std::uint32_t s_checksum;
};
static_assert(sizeof(Ext4SuperBlock) == 1024);

// The group descriptor; the first 32 bytes always, the remaining 32 only with the 64bit feature (s_desc_size >= 64).
struct Ext4GroupDesc
{
    std::uint32_t bg_block_bitmap_lo;
    std::uint32_t bg_inode_bitmap_lo;
    std::uint32_t bg_inode_table_lo;
    std::uint16_t bg_free_blocks_count_lo;
    std::uint16_t bg_free_inodes_count_lo;
    std::uint16_t bg_used_dirs_count_lo;
    std::uint16_t bg_flags;
    std::uint32_t bg_exclude_bitmap_lo;
    std::uint16_t bg_block_bitmap_csum_lo;
    std::uint16_t bg_inode_bitmap_csum_lo;
    std::uint16_t bg_itable_unused_lo;
    std::uint16_t bg_checksum;
    // 64bit feature only.
    std::uint32_t bg_block_bitmap_hi;
    std::uint32_t bg_inode_bitmap_hi;
    std::uint32_t bg_inode_table_hi;
    std::uint16_t bg_free_blocks_count_hi;
    std::uint16_t bg_free_inodes_count_hi;
    std::uint16_t bg_used_dirs_count_hi;
    std::uint16_t bg_itable_unused_hi;
    std::uint32_t bg_exclude_bitmap_hi;
    std::uint16_t bg_block_bitmap_csum_hi;
    std::uint16_t bg_inode_bitmap_csum_hi;
    std::uint32_t bg_reserved;
};
static_assert(sizeof(Ext4GroupDesc) == 64);

// The first 160 bytes of an inode (the inode on disk is s_inode_size bytes, at least 128; fields past i_osd2 exist only when
// i_extra_isize says so, and the reader zero-fills what the inode does not contain).
struct Ext4Inode
{
    std::uint16_t i_mode;
    std::uint16_t i_uid;
    std::uint32_t i_size_lo;
    std::uint32_t i_atime;
    std::uint32_t i_ctime;
    std::uint32_t i_mtime;
    std::uint32_t i_dtime;
    std::uint16_t i_gid;
    std::uint16_t i_links_count;
    std::uint32_t i_blocks_lo;
    std::uint32_t i_flags;
    std::uint32_t i_osd1;
    std::uint8_t i_block[60]; // extent tree root, block map or fast symlink text
    std::uint32_t i_generation;
    std::uint32_t i_file_acl_lo;
    std::uint32_t i_size_high;
    std::uint32_t i_obso_faddr;
    std::uint8_t i_osd2[12];
    std::uint16_t i_extra_isize;
    std::uint16_t i_checksum_hi;
    std::uint32_t i_ctime_extra;
    std::uint32_t i_mtime_extra;
    std::uint32_t i_atime_extra;
    std::uint32_t i_crtime;
    std::uint32_t i_crtime_extra;
    std::uint32_t i_version_hi;
    std::uint32_t i_projid;
};
static_assert(sizeof(Ext4Inode) == 160);

// Header of an extent tree node (in i_block, or at the start of a block).
struct Ext4ExtentHeader
{
    std::uint16_t eh_magic; // 0xF30A
    std::uint16_t eh_entries;
    std::uint16_t eh_max;
    std::uint16_t eh_depth; // 0 = the entries are leaf extents
    std::uint32_t eh_generation;
};
static_assert(sizeof(Ext4ExtentHeader) == 12);

// Leaf entry: ee_len is 1..32768 for an initialised extent and 32769..65535 for an uninitialised one of ee_len - 32768 blocks.
struct Ext4Extent
{
    std::uint32_t ee_block;
    std::uint16_t ee_len;
    std::uint16_t ee_start_hi;
    std::uint32_t ee_start_lo;
};
static_assert(sizeof(Ext4Extent) == 12);

// Index entry of an inner node.
struct Ext4ExtentIdx
{
    std::uint32_t ei_block;
    std::uint32_t ei_leaf_lo;
    std::uint16_t ei_leaf_hi;
    std::uint16_t ei_unused;
};
static_assert(sizeof(Ext4ExtentIdx) == 12);

// Fixed part of a directory entry (the name follows). With the filetype feature name_len is 8 bits and file_type the next byte;
// without it name_len is 16 bits.
struct Ext4DirEntryHeader
{
    std::uint32_t inode;
    std::uint16_t rec_len;
    std::uint8_t name_len;
    std::uint8_t file_type;
};
static_assert(sizeof(Ext4DirEntryHeader) == 8);

#pragma pack(pop)

namespace Ext4
{

constexpr std::uint16_t SuperMagic = 0xEF53;
constexpr std::uint16_t ExtentMagic = 0xF30A;
constexpr std::uint64_t SuperBlockOffset = 1024;
constexpr std::uint32_t RootInode = 2;

// s_feature_incompat
constexpr std::uint32_t IncompatCompression = 0x0001;
constexpr std::uint32_t IncompatFileType = 0x0002;
constexpr std::uint32_t IncompatJournalDev = 0x0008;
constexpr std::uint32_t IncompatMetaBg = 0x0010;
constexpr std::uint32_t IncompatExtents = 0x0040;
constexpr std::uint32_t Incompat64Bit = 0x0080;
constexpr std::uint32_t IncompatInlineData = 0x8000;
constexpr std::uint32_t IncompatEncrypt = 0x10000;

// i_flags
constexpr std::uint32_t ExtentsFl = 0x00080000;
constexpr std::uint32_t InlineDataFl = 0x10000000;

// i_mode
constexpr std::uint16_t ModeTypeMask = 0xF000;
constexpr std::uint16_t ModeSymlink = 0xA000;
constexpr std::uint16_t ModeRegular = 0x8000;
constexpr std::uint16_t ModeDirectory = 0x4000;

// Directory entry file_type
constexpr std::uint8_t FtUnknown = 0;
constexpr std::uint8_t FtRegular = 1;
constexpr std::uint8_t FtDirectory = 2;
constexpr std::uint8_t FtSymlink = 7;

// A target of this many bytes or fewer is stored in i_block (a "fast" symlink); the kernel's limit is 59 (60 with the NUL).
constexpr std::uint64_t FastSymlinkMax = 59;

} // namespace Ext4

} // namespace RetroManager
