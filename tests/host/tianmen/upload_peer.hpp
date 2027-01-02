// SPDX-License-Identifier: GPL-3.0-or-later
// Private socketpair for the standalone Android test only. Fork before GPU init.
#include <sys/socket.h>
#include <sys/wait.h>
#include <signal.h>
#include <dirent.h>

struct Peer {
    int sock=-1;
    pid_t child=-1;
    unsigned frame=0;
    bool returned=false;
    bool stale=false;
    AHardwareBuffer* slots[4]{};
    void clear() {
        for(auto& slot:slots) {
            if(slot) AHardwareBuffer_release(slot);
            slot=nullptr;
        }
    }
    static bool fresh(unsigned i) {
#ifdef TM_CACHE
        return i<4;
#else
        (void)i;
        return true;
#endif
    }
    AHardwareBuffer* receive(unsigned i) {
        auto& slot=slots[i%4];
        if(fresh(i)) {
            if(slot) AHardwareBuffer_release(slot);
            slot=nullptr;
            if(AHardwareBuffer_recvHandleFromUnixSocket(sock,&slot)) return nullptr;
        }
        auto result=slot;
#ifdef TM_CACHE
        if(slot) AHardwareBuffer_acquire(slot);
#else
        slot=nullptr;
#endif
        return result;
    }
    static void stats(const char* who,pid_t pid,unsigned n) {
        char path[64];
        snprintf(path,sizeof path,"/proc/%d/fd",pid);
        DIR* dir=opendir(path);
        int count=0;
        if(dir) {
            while(auto e=readdir(dir)) if(e->d_name[0]!='.') ++count;
            closedir(dir);
        }
        snprintf(path,sizeof path,"/proc/%d/statm",pid);
        long pages=-1;
        if(auto f=fopen(path,"r")) {
            if(fscanf(f,"%*d %ld",&pages)!=1) pages=-1;
            fclose(f);
        }
        printf("%s %u fd=%d rssKB=%ld\n",who,n,count,pages*(sysconf(_SC_PAGESIZE)/1024));
    }
    ~Peer() {
        clear();
        if(sock>=0) close(sock);
        if(child>0) { kill(child,SIGKILL); waitpid(child,nullptr,0); }
    }
    bool transfer(bool sendSide,unsigned index,int& fd) {
        uint32_t tag=index*2+(fd>=0);
        iovec v{&tag,sizeof tag};
        alignas(cmsghdr) char aux[CMSG_SPACE(sizeof(int))]{};
        msghdr msg{};
        msg.msg_iov=&v;
        msg.msg_iovlen=1;
        if(!sendSide || fd>=0) {
            msg.msg_control=aux;
            msg.msg_controllen=sizeof aux;
        }
        if(sendSide) {
            if(fd>=0) {
                auto c=CMSG_FIRSTHDR(&msg);
                c->cmsg_level=SOL_SOCKET;
                c->cmsg_type=SCM_RIGHTS;
                c->cmsg_len=CMSG_LEN(sizeof(int));
                memcpy(CMSG_DATA(c),&fd,sizeof fd);
            }
            bool ok=sendmsg(sock,&msg,MSG_NOSIGNAL)==sizeof tag;
            if(fd>=0) close(fd);
            return ok;
        }
        fd=-1;
        if(recvmsg(sock,&msg,MSG_CMSG_CLOEXEC)!=sizeof tag) return false;
        auto c=CMSG_FIRSTHDR(&msg);
        if(c && c->cmsg_level==SOL_SOCKET && c->cmsg_type==SCM_RIGHTS &&
           c->cmsg_len==CMSG_LEN(sizeof(int))) memcpy(&fd,CMSG_DATA(c),sizeof fd);
        if((msg.msg_flags&(MSG_TRUNC|MSG_CTRUNC)) || tag!=index*2+(fd>=0)) {
            if(fd>=0) close(fd);
            return false;
        }
        return true;
    }
    int run(unsigned frames,bool early) {
        for(unsigned i=0;i<frames;++i) {
            int fd=-1;
            // Match single-process timing: do not render during pacing sleep.
            if(!transfer(false,i,fd) || fd>=0) return 23;
            auto buf=pool.produce(&i,fd,paint);
            if(!buf || (fresh(i) && AHardwareBuffer_sendHandleToUnixSocket(buf,sock)) ||
               !transfer(true,i,fd)) return 21;
            if(early && i==8) return 0;
            fd=-1;
            if(!transfer(false,i,fd)) return 22;
            decltype(pool)::complete(&pool,fd);
        }
        return 0;
    }
    bool start(unsigned frames,bool early) {
        int pair[2];
        if(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair)) return false;
        timeval t{2,0};
        for(auto s:pair) if(setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t)) return false;
        child=fork();
        if(!child) {
            close(pair[0]);
            sock=pair[1];
            _exit(run(frames,early));
        }
        close(pair[1]);
        sock=pair[0];
        return child>0;
    }
    bool finish(int expected=0) {
        int status=0;
        if(waitpid(child,&status,0)!=child) return false;
        child=-1;
        return WIFEXITED(status) && WEXITSTATUS(status)==expected;
    }
    static void release(void* ctx,int fence) {
        auto& p=*static_cast<Peer*>(ctx);
        p.returned=p.transfer(true,p.frame-unsigned(p.stale),fence);
    }
};
