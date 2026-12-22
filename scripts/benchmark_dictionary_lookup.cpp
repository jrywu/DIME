// Compare exact CIN, hash, and SQLite lookups. Run: lookup.exe <CIN> <DB> <array|phone>
// The fixture has d(k TEXT,n INTEGER,v TEXT,PRIMARY KEY(k,n)) WITHOUT ROWID in CIN order.
#include "Private.h"
#include "Globals.h"
#include "DIME.h"
#include "TableDictionaryEngine.h"
#include "File.h"
#include <winsqlite/winsqlite3.h>
#include <algorithm>
#include <random>
#include <numeric>
#include <unordered_map>
#include <chrono>
using S=std::wstring;
using Rows=std::vector<S>;
using Clock=std::chrono::steady_clock;
// Keep the CIN parser and initial index. Omit the timestamp check after loading the file.
struct FrozenFile : CFile {
    const WCHAR* GetReadBufferPointer(BOOL* reloaded=nullptr) override {
        if(!_pReadBuffer) return CFile::GetReadBufferPointer(reloaded);
        if(reloaded) *reloaded=FALSE;
        return _pReadBuffer;
    }
};
void check(bool ok){if(!ok){fprintf(stderr,"benchmark check failed\n");exit(2);}}
S col(sqlite3_stmt* s,int i){
    auto p=(const wchar_t*)sqlite3_column_text16(s,i);
    check(p!=nullptr);
    return S(p,sqlite3_column_bytes16(s,i)/2);
}
struct Query {
    sqlite3* db=nullptr;
    sqlite3_stmt* q=nullptr;
    void prepare(){
        check(sqlite3_prepare_v2(db,"SELECT v FROM d WHERE k=? ORDER BY n",-1,&q,nullptr)==0);
    }
    Rows get(const S& k){
        Rows out;
        check(sqlite3_bind_text16(q,1,k.data(),int(2*k.size()),SQLITE_TRANSIENT)==0);
        int rc;
        while((rc=sqlite3_step(q))==SQLITE_ROW) out.push_back(col(q,0));
        check(rc==SQLITE_DONE && sqlite3_reset(q)==0);
        return out;
    }
    ~Query(){sqlite3_finalize(q);sqlite3_close(db);}
};
int wmain(int argc,wchar_t** argv){
    check(argc==4);
    bool phone=wcscmp(argv[3],L"phone")==0;
    CFile array;
    CPhoneticFile phonetic(2,false);
    CFile* f=phone?static_cast<CFile*>(&phonetic):&array;
    check(f->CreateFile(argv[1],GENERIC_READ,OPEN_EXISTING,FILE_SHARE_READ));
    CTableDictionaryEngine engine(1028,f,DICTIONARY_TYPE::CIN_DICTIONARY);
    engine.ParseConfig(phone?IME_MODE::IME_MODE_PHONETIC:IME_MODE::IME_MODE_ARRAY);
    FrozenFile frozen;
    check(frozen.CreateFile(argv[1],GENERIC_READ,OPEN_EXISTING,FILE_SHARE_READ));
    CTableDictionaryEngine cached(1028,&frozen,DICTIONARY_TYPE::CIN_DICTIONARY);
    cached.ParseConfig(phone?IME_MODE::IME_MODE_PHONETIC:IME_MODE::IME_MODE_ARRAY);
    Query disk,mem;
    check(sqlite3_open16(argv[2],&disk.db)==0);
    check(sqlite3_open(":memory:",&mem.db)==0);
    auto copy=sqlite3_backup_init(mem.db,"main",disk.db,"main");
    check(copy && sqlite3_backup_step(copy,-1)==SQLITE_DONE && sqlite3_backup_finish(copy)==0);
    disk.prepare();mem.prepare();
    sqlite3_stmt* scan=nullptr;
    check(sqlite3_prepare_v2(mem.db,"SELECT k,v FROM d ORDER BY k,n",-1,&scan,nullptr)==0);
    std::unordered_map<S,Rows> hash;
    Rows keys;
    int count=0,rc;
    while((rc=sqlite3_step(scan))==SQLITE_ROW){
        auto k=col(scan,0);
        if(keys.empty() || keys.back()!=k)keys.push_back(k);
        hash[k].push_back(col(scan,1));count++;
    }
    check(rc==SQLITE_DONE && count==(phone?97925:32851));
    sqlite3_finalize(scan);
    printf("%ls SQLite %s rows=%d codes=%zu radicals=%zu\n",argv[3],sqlite3_libversion(),count,keys.size(),engine.GetRadicalMap()->size());
    std::mt19937 gen(159);
    std::shuffle(keys.begin(),keys.end(),gen);
    Rows misses;
    for(auto k:keys){
        auto m=k+L"x";
        if(!hash.count(m) && m.size()<= (phone?4:5)) misses.push_back(m);
        if(misses.size()==128)break;
    }
    auto query=[&](int kind,const S& k)->Rows{
        if(kind==1){auto it=hash.find(k);return it==hash.end()?Rows{}:it->second;}
        if(kind==2)return mem.get(k);
        if(kind==3 || kind==4)return disk.get(k);
        CStringRange code;code.Set(k.data(),k.size());
        CDIMEArray<CCandidateListItem> items;
        (kind==5?cached:engine).CollectWord(&code,&items);
        Rows out;
        for(UINT i=0;i<items.Count();i++){
            auto& w=items.GetAt(i)->_ItemString;
            out.emplace_back(w.Get(),w.GetLength());
        }
        return out;
    };
    for(auto group:{&keys,&misses}){
        const int reps=3;
        const char* names[]={"DIME","hash","sqlite_mem","sqlite_file","sqlite_tx","CIN_frozen"};
        size_t n=0;int bad=0;
        for(auto& k:*group){
            auto ref=query(1,k);n+=ref.size();
            for(int j:{0,2,3,5})if(query(j,k)!=ref){if(++bad<6)printf("mismatch %s %ls expected=%zu got=%zu\n",names[j],k.c_str(),ref.size(),query(j,k).size());}
        }
        printf("%s keys=%zu words=%zu mismatch=%d\n",group==&keys?"hit":"miss",group->size(),n,bad);fflush(stdout);
        if(bad || group->empty())return 3;
        for(int round=0;round<reps;round++){
            std::shuffle(group->begin(),group->end(),gen);
            for(int b=0;b<6;b++){
                int j=(round+b)%6;
                if(j==4)check(sqlite3_exec(disk.db,"BEGIN",nullptr,nullptr,nullptr)==0);
                if(j==1){
                    // Time batches because one hash lookup can take less than one timer tick.
                    const int passes=int(500000/group->size())+1;
                    size_t returned=0;
                    auto start=Clock::now();
                    for(int r=0;r<passes;r++)for(auto& k:*group) returned+=query(j,k).size();
                    auto elapsed=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
                    check(returned==passes*n);
                    printf("%d hash n=%zu us mean=%.4f\n",round+1,passes*group->size(),elapsed/(passes*group->size()));
                    continue;
                }
                std::vector<double> times;
                int repeats=(j==0 || j==5)?1:int(10000/group->size())+1;
                times.reserve(group->size()*repeats);
                size_t total=0;
                for(int r=0;r<repeats;r++)for(auto& k:*group){
                    auto start=Clock::now();
                    auto out=query(j,k);
                    auto end=Clock::now();
                    total+=out.size();
                    times.push_back(std::chrono::duration<double,std::micro>(end-start).count());
                }
                check(total==n*repeats);
                if(j==4)check(sqlite3_exec(disk.db,"COMMIT",nullptr,nullptr,nullptr)==0);
                std::sort(times.begin(),times.end());
                printf("%d %s n=%zu us mean=%.4f median=%.4f p95=%.4f\n",round+1,names[j],times.size(),std::accumulate(times.begin(),times.end(),0.)/times.size(),times[times.size()/2],times[times.size()*95/100]);
                fflush(stdout);
            }
        }
    }
}

