// muller.cpp with the computation in the child of a fork: the lines of the
// search space of verrou_dd_stdout come from the child
#include <iostream>
#include <unistd.h>
#include <sys/wait.h>

#ifdef WITH_VERROU_TASK
#include "valgrind/libverrouTask.h"
#endif

typedef double Realtype;

Realtype muller(size_t nt,bool verbose=false, bool withEmptyLine=false, bool debugPrev=false, bool debugPost=false){
    Realtype x0 = 11./2.;
    Realtype x1 = 61./11.;

    std::cout << "begin iter"<<std::endl;
    for(size_t it=0; it < nt ; it++){
#ifdef WITH_VERROU_TASK
        verrou_task("muller_iter",it);
#endif

        Realtype temp0 = 3000./x0;
        Realtype temp1 = 1130. - temp0;
        Realtype temp2 = temp1 /x1 ;

        Realtype x2 = 111. - temp2;
	if(debugPrev){
	  std::cout << "debugPrev"<<std::endl;
	}

        if(verbose){
           std::cout <<"it: "<< it
                     << "\tx2: "<<x2
                     <<"\ttemp0: "<<temp0//<< std::flush
                     <<"\ttemp1: "<<temp1
                     <<"\ttemp2: "<<temp2 
                     <<"addr: "<< &temp1
                     << std::endl<< std::flush;
        }
	if(withEmptyLine){
	  std::cout << std::endl<< std::flush;
	}
	if(debugPost){
	  std::cout << "debugPost"<<std::endl;
	}

        x0 = x1;
        x1 = x2;
    }
    std::cout <<"x["<<nt<<"]="<<x1<<std::endl;
    return x1;
}

int main(int argc, char** argv){
#ifdef WITH_VERROU_TASK
  verrou_task_init();
#endif

  bool withEmptyLine(false);
  bool debugPrev(false);
  bool debugPost(false);
  for(size_t i=1; i< argc; i++){
    if(std::string(argv[i])==std::string("emptyLine")){
      withEmptyLine=true;
      continue;
    }
    if(std::string(argv[i])==std::string("debugPrev")){
      debugPrev=true;
      continue;
    }
    if(std::string(argv[i])==std::string("debugPost")){
      debugPost=true;
      continue;
    }
  }
  std::cout << "parent start" << std::endl;
  pid_t pid=fork();
  if(pid==0){ muller(12,true,withEmptyLine, debugPrev, debugPost); return 0; }
  waitpid(pid,NULL,0);
  std::cout << "parent end" << std::endl;
  //  muller(3000,true,withEmptyLine, debugPrev, debugPost);
#ifdef WITH_VERROU_TASK
  verrou_task_finalize();
#endif

}
