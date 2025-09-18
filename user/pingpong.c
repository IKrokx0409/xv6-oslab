#include "kernel/types.h"
#include "user.h"

int main(int argc,char* argv[]){
    
    int p2c[2];
    int c2p[2];

    char buf[8];

    pipe(p2c); // 创建管道
    pipe(c2p);
    int child_pid = fork();   // 创建子进程

    int parent_pid = getpid();
    

    if(child_pid == 0) {  // child
        close(p2c[1]);
        close(c2p[0]);

        int pid = getpid();
        int rec_parent_pid;

        read(p2c[0], &rec_parent_pid, sizeof(rec_parent_pid));
        wait(0);

        printf("%d: received ping from pid %d\n", pid, rec_parent_pid);
        write(c2p[1], buf, 1);

        close(p2c[0]);
        close(c2p[1]);
        exit(0);
    }

    else{       // parent
        close(p2c[0]);
        close(c2p[1]);

        write(p2c[1], &parent_pid, sizeof(parent_pid));
        wait(0);
        printf("%d: received pong from pid %d\n", parent_pid, child_pid);
        read(c2p[0], buf, 1);

        wait(0);

        close(p2c[1]);
        close(c2p[0]);
        exit(0);
    }
}