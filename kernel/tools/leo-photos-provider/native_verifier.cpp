#include "native_verifier.hpp"

// Allocation-free parsing and verification only. Platform hashing and live
// process/credential enforcement belong to a trusted, separately reviewed adapter.
namespace leo_photos {
namespace {
bool within(size_t offset, size_t length, size_t total) {
    return offset <= total && length <= total-offset;
}
uint32_t be32(const uint8_t *p) {
    return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];
}
uint32_t le32(const uint8_t *p) {
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
Bytes span(Bytes bytes, size_t offset, size_t length) {
    return Bytes{bytes.data+offset,length}; // all callers first check bounds
}
bool equal(Bytes a, Bytes b) {
    if (a.size != b.size) return false;
    uint8_t difference=0;
    for (size_t i=0;i<a.size;++i) difference |= a.data[i]^b.data[i];
    return difference==0;
}
size_t literal_length(const char *text) {
    size_t length=0; while (text[length]) ++length; return length;
}
bool literal(Bytes bytes,const char *text) {
    return equal(bytes,Bytes{reinterpret_cast<const uint8_t *>(text),literal_length(text)});
}
bool zero(Bytes bytes) {
    uint8_t total=0; for(size_t i=0;i<bytes.size;++i) total|=bytes.data[i]; return total==0;
}
struct Slot { uint32_t type, offset, length; };
enum Kind { Boolean, String, Array, Integer, Dictionary };
struct Value { Kind kind; bool boolean, all_strings; };

// Deliberately limited to the XML syntax in the approved original blobs.
// No entity expansion, DTD loading, alternate plist encoding, or truth coercion.
class XML {
    Bytes bytes_;
    size_t position_, keys_used_;
    Bytes keys_[128];
    bool platform_present_, platform_;

    void whitespace() {
        while(position_<bytes_.size) {
            uint8_t c=bytes_.data[position_];
            if(c!=' ' && c!='\t' && c!='\r' && c!='\n') break;
            ++position_;
        }
    }
    bool take(const char *text) {
        size_t length=literal_length(text);
        if(!within(position_,length,bytes_.size) ||
           !equal(span(bytes_,position_,length),
                  Bytes{reinterpret_cast<const uint8_t *>(text),length})) return false;
        position_+=length; return true;
    }
    bool starts(const char *text) {
        size_t saved=position_; bool found=take(text); position_=saved; return found;
    }
    bool text(const char *open,const char *close,Bytes *result) {
        if(!take(open)) return false;
        size_t first=position_;
        while(position_<bytes_.size && bytes_.data[position_]!='<') {
            uint8_t c=bytes_.data[position_];
            if(c=='&' || (c<32 && c!='\t' && c!='\r' && c!='\n')) return false;
            ++position_;
        }
        *result=span(bytes_,first,position_-first);
        return take(close);
    }
    Error value(size_t depth,Value *out) {
        if(depth>16) return EntitlementsXML;
        whitespace();
        if(take("<true/>")) { *out=Value{Boolean,true,false}; return Ok; }
        if(take("<false/>")) { *out=Value{Boolean,false,false}; return Ok; }
        if(take("<string/>")) { *out=Value{String,false,false}; return Ok; }
        if(starts("<string>")) {
            Bytes unused;
            if(!text("<string>","</string>",&unused)) return EntitlementsXML;
            *out=Value{String,false,false}; return Ok;
        }
        if(starts("<integer>")) {
            Bytes digits;
            if(!text("<integer>","</integer>",&digits) || !digits.size) return EntitlementsXML;
            size_t i=digits.data[0]=='-' ? 1 : 0;
            if(i==digits.size) return EntitlementsXML;
            uint64_t n=0,limit=i ? UINT64_C(9223372036854775808) : UINT64_C(9223372036854775807);
            for(;i<digits.size;++i) {
                if(digits.data[i]<'0' || digits.data[i]>'9') return EntitlementsXML;
                unsigned digit=digits.data[i]-'0';
                if(n>(limit-digit)/10) return EntitlementsXML;
                n=n*10+digit;
            }
            *out=Value{Integer,false,false}; return Ok;
        }
        if(take("<array/>")) { *out=Value{Array,false,true}; return Ok; }
        if(take("<array>")) {
            bool strings=true;
            for(;;) {
                whitespace();
                if(take("</array>")) break;
                Value item;
                Error error=value(depth+1,&item); if(error!=Ok) return error;
                strings=strings && item.kind==String;
            }
            *out=Value{Array,false,strings}; return Ok;
        }
        if(take("<dict/>")) { *out=Value{Dictionary,false,false}; return Ok; }
        if(take("<dict>")) {
            const size_t marker=keys_used_;
            for(;;) {
                whitespace();
                if(take("</dict>")) break;
                Bytes key;
                if(!text("<key>","</key>",&key) || !key.size || keys_used_==128)
                    return EntitlementsXML;
                for(size_t i=marker;i<keys_used_;++i)
                    if(equal(keys_[i],key)) return EntitlementsXML;
                keys_[keys_used_++]=key;
                Value item;
                Error error=value(depth+1,&item); if(error!=Ok) return error;
                if(depth==0) {
                    bool is_platform=literal(key,"platform-application");
                    bool wants_bool=is_platform || literal(key,"checklessPersistentURLTranslation") ||
                                    literal(key,"com.apple.private.tcc.manager");
                    bool wants_strings=literal(key,"seatbelt-profiles") ||
                                       literal(key,"com.apple.private.tcc.allow");
                    if((wants_bool && item.kind!=Boolean) ||
                       (wants_strings && (item.kind!=Array || !item.all_strings)))
                        return EntitlementType;
                    if(is_platform) { platform_present_=true; platform_=item.boolean; }
                }
            }
            keys_used_=marker;
            *out=Value{Dictionary,false,false}; return Ok;
        }
        return EntitlementsXML;
    }
public:
    explicit XML(Bytes bytes):bytes_(bytes),position_(0),keys_used_(0),
                              platform_present_(false),platform_(false) {}
    Error parse(bool *platform_present,bool *platform) {
        whitespace();
        if(starts("<?xml") && !take("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"))
            return EntitlementsXML;
        whitespace();
        if(starts("<!DOCTYPE") &&
           !take("<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"))
            return EntitlementsXML;
        whitespace();
        if(!take("<plist version=\"1.0\">") && !take("<plist>")) return EntitlementsXML;
        Value root;
        Error error=value(0,&root); if(error!=Ok) return error;
        whitespace();
        if(root.kind!=Dictionary || !take("</plist>")) return EntitlementsXML;
        whitespace();
        if(position_!=bytes_.size) return EntitlementsXML;
        *platform_present=platform_present_; *platform=platform_;
        return Ok;
    }
};

Error digest_matches(Bytes bytes,Bytes approved,const Digests &digests,bool sha256) {
    uint8_t result[32]={0};
    bool success=sha256 ? digests.sha256(bytes,result,digests.context)
                        : digests.sha1(bytes,result,digests.context);
    if(!success) return CryptoUnavailable;
    return equal(Bytes{result,sha256 ? size_t(32):size_t(20)},approved) ? Ok : ImagePin;
}
} // namespace

Error verify_image(Bytes image,const Manifest &pin,uint32_t uid,
                   const Digests &digests,VerifiedImage *output) {
    if(output) *output=VerifiedImage{};
    if(!output || !digests.sha1 || !digests.sha256 || !pin.identifier.data ||
       !pin.identifier.size || pin.identifier.size>255 ||
       (pin.entitlements_present ? pin.entitlements_length<8 ||
        pin.entitlements_length>65536 : pin.entitlements_length!=0)) return InvalidManifest;
    if(uid!=pin.expected_uid) return WrongUID;
    if(!image.data || image.size<28 || image.size>16*1024*1024) return ImageBounds;
    if(le32(image.data)!=0xfeedface || le32(image.data+4)!=12 ||
       le32(image.data+12)!=2) return Unsupported;
    uint32_t commands=le32(image.data+16),command_size=le32(image.data+20);
    if(!commands || commands>1024 || command_size<commands*8 ||
       !within(28,command_size,image.size)) return LoadCommands;
    size_t end=28+command_size,position=28;
    uint32_t signature_offset=0,signature_size=0;
    bool have_signature=false;
    for(uint32_t i=0;i<commands;++i) {
        if(!within(position,8,end)) return LoadCommands;
        uint32_t command=le32(image.data+position),length=le32(image.data+position+4);
        if(length<8 || length%4 || !within(position,length,end)) return LoadCommands;
        if(command==0x1d) {
            if(have_signature || length!=16) return LoadCommands;
            have_signature=true;
            signature_offset=le32(image.data+position+8);
            signature_size=le32(image.data+position+12);
        }
        position+=length;
    }
    if(position!=end) return LoadCommands;
    if(!have_signature || signature_offset<end || signature_size<12 ||
       !within(signature_offset,signature_size,image.size) ||
       size_t(signature_offset)+signature_size!=image.size) return SignatureExtent;
    Bytes signature=span(image,signature_offset,signature_size);
    uint32_t length=be32(signature.data+4),count=be32(signature.data+8);
    if(be32(signature.data)!=0xfade0cc0 || length<12 || length>signature.size ||
       !count || count>16 || 12+count*8>length || signature.size-length>31 ||
       !zero(span(signature,length,signature.size-length))) return Superblob;
    Slot slots[16];
    int cd_index=-1,ent_index=-1;
    for(uint32_t i=0;i<count;++i) {
        Slot &s=slots[i];
        s.type=be32(signature.data+12+i*8);
        s.offset=be32(signature.data+16+i*8);
        for(uint32_t j=0;j<i;++j) if(s.type==slots[j].type) return DuplicateSlot;
        if(s.offset<12+count*8 || !within(s.offset,8,length)) return SlotBounds;
        s.length=be32(signature.data+s.offset+4);
        if(s.length<8 || !within(s.offset,s.length,length)) return SlotBounds;
        for(uint32_t j=0;j<i;++j)
            if(!(size_t(s.offset)+s.length<=slots[j].offset ||
                 s.offset>=size_t(slots[j].offset)+slots[j].length)) return Overlap;
        if(s.type==0) cd_index=int(i);
        if(s.type==5) ent_index=int(i);
    }
    if(cd_index<0) return Directory;
    Bytes cd=span(signature,slots[cd_index].offset,slots[cd_index].length);
    if(cd.size<48 || be32(cd.data)!=0xfade0c02 || be32(cd.data+4)!=cd.size) return Directory;
    if(be32(cd.data+8)!=0x20100 || cd.data[36]!=20 || cd.data[37]!=1 ||
       cd.data[39]!=12 || be32(cd.data+44)) return Unsupported;
    if(cd.data[38] || be32(cd.data+40)) return Directory;
    uint32_t ho=be32(cd.data+16),ident=be32(cd.data+20),special=be32(cd.data+24),
             pages=be32(cd.data+28),limit=be32(cd.data+32);
    if(special>16 || ho<48+special*20 ||
       uint64_t(ho)+uint64_t(pages)*20!=cd.size) return Directory;
    uint32_t first_hash=ho-special*20;
    if(ident<48 || ident>=first_hash) return Identifier;
    size_t nul=ident;
    while(nul<first_hash && cd.data[nul]) ++nul;
    if(nul==first_hash || nul==ident || nul-ident>255) return Identifier;
    Bytes identifier=span(cd,ident,nul-ident);
    if(limit!=signature_offset || pages!=(uint64_t(limit)+4095)/4096) return Coverage;
    Error error=digest_matches(cd,Bytes{pin.cdhash,20},digests,false);
    if(error!=Ok) return error==CryptoUnavailable ? error:DirectoryPin;
    if(!equal(identifier,pin.identifier)) return Identifier;
    for(uint32_t i=0;i<count;++i) {
        const Slot &s=slots[i];
        if(s.type>0 && s.type<=special) {
            error=digest_matches(span(signature,s.offset,s.length),
                                 span(cd,ho-s.type*20,20),digests,false);
            if(error!=Ok) return error==CryptoUnavailable ? error:SpecialSlot;
        }
    }
    VerifiedImage verified={};
    verified.identifier=identifier; verified.code_pages=pages;
    if(ent_index<0) {
        if((special>=5 && !zero(span(cd,ho-100,20))) || pin.entitlements_present)
            return EntitlementsPin;
    } else {
        const Slot &s=slots[ent_index];
        Bytes ent=span(signature,s.offset,s.length);
        if(special<5 || be32(ent.data)!=0xfade7171 || !pin.entitlements_present ||
           ent.size!=pin.entitlements_length) return EntitlementsPin;
        error=digest_matches(ent,Bytes{pin.entitlements_sha1,20},digests,false);
        if(error!=Ok) return error==CryptoUnavailable ? error:EntitlementsPin;
        XML xml(span(ent,8,ent.size-8));
        error=xml.parse(&verified.platform_present,&verified.platform);
        if(error!=Ok) return error;
        verified.entitlements_blob=ent;
    }
    for(uint32_t i=0;i<count;++i)
        if(slots[i].type!=0 && slots[i].type!=2 && slots[i].type!=5 && slots[i].type!=65536)
            return Unsupported;
    for(uint32_t page=0;page<pages;++page) {
        size_t start=size_t(page)*4096,length=limit-start;
        if(length>4096) length=4096;
        error=digest_matches(span(image,start,length),span(cd,ho+page*20,20),digests,false);
        if(error!=Ok) return error==CryptoUnavailable ? error:CodePage;
    }
    error=digest_matches(image,Bytes{pin.image_sha256,32},digests,true);
    if(error!=Ok) return error;
    *output=verified;
    return Ok;
}
} // namespace leo_photos
