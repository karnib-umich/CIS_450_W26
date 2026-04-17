#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <semaphore.h>
#include <sys/time.h>
#include <assert.h>

#define MAX_CARS 8
#define collision_circles 11
#define EVENTS 100

sem_t collision_circles_sema[collision_circles];

pthread_mutex_t head_of_line_North = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t head_of_line_South = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t head_of_line_East = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t head_of_line_West = PTHREAD_MUTEX_INITIALIZER;

// defines the collision circles for semaphores
#define  WEST_INTERSECTION       0
#define  NWCROSS1                1
#define  NWCROSS2                2
#define  NWCROSS3                3
#define  NWCROSS4                4
#define  SOUTH_INTERSECTION      5
#define  STRAIGHT_CROSS_NORTH    6
#define  STRAIGHT_CROSS1         7
#define  STRAIGHT_CROSS2         8
#define  STRAIGHT_CROSS4         9
#define  NECROSS0               10

// keeps track of the events so it can printed in order at the end
typedef struct _eventLogger {
   double time;
   int cid;
   char dir_original;
   char dir_target;
   int action; // 0 for arriving, 1 for crossing, 2 for exiting
} eventLogger;
eventLogger events[EVENTS];
int event_count = 0;

pthread_mutex_t event_lock = PTHREAD_MUTEX_INITIALIZER;

void logEvents(double time, int cid, char dir_original, char dir_target, int action) {
    pthread_mutex_lock(&event_lock);
    if (event_count < EVENTS) {
        events[event_count].time = time;
        events[event_count].cid = cid;
        events[event_count].dir_original = dir_original;
        events[event_count].dir_target = dir_target;
        events[event_count].action = action;
        event_count++;
    }
    pthread_mutex_unlock(&event_lock);
}

// hold the directions for the travel of each car
typedef struct _directions {
char dir_original;
char dir_target;
} directions;

typedef struct _car {
    int cid;
    double arrival_time;
    directions dir;
    pthread_t threadid;
    int arrived;
    int crossing;
    int exited;
} car_t;

car_t cars[MAX_CARS];
int num_cars = 8;
double current_time = 0.0;


// erader and writer locks per direction
int reader_count[4] = {0, 0, 0, 0};
pthread_mutex_t read_lock[4];
pthread_mutex_t write_lock[4];

pthread_mutex_t arrival_lock = PTHREAD_MUTEX_INITIALIZER;

void ArriveIntersection(directions dir);
void CrossIntersection(directions dir);
void ExitIntersection(directions dir);

int dir_to_num(char d){
    if (d == '^') return 0;
    else if (d == '>') return 1;
    else if (d == 'v') return 2;
    else if (d == '<') return 3;
    else return -1; // invalid direction
}

int get_crossing_time(char original, char target) {
    if(original == target) return 4; // going straight
    if ((original == '^' && target == '<') ||
    (original == '<' && target == 'v') ||
    (original == 'v' && target == '>' || 
    (original == '>' && target == '^'))) {
        return 5; // turning left
    }

    if ((original == '^' && target == '>') ||
    (original == '>' && target == 'v') ||
    (original == 'v' && target == '<' || 
    (original == '<' && target == '^'))) {
        return 3; // turning right
    }
    else {
        printf("ERROR: invalid direction combination\n");
        exit(1);
    }
}

void Car(directions dir) {
ArriveIntersection(dir);
CrossIntersection(dir);
ExitIntersection(dir);
}

void *CarThread(void *arg) {
    int index = *(int *)arg;
    free(arg);
    directions dir = cars[index].dir;
    Car(dir);
    return NULL;
}

void ArriveIntersection(directions dir) {
    int cid;
    double arrival_time;

    for (int i = 0; i < num_cars; i++) {
        if (cars[i].dir.dir_original == dir.dir_original && cars[i].dir.dir_target == dir.dir_target) {
            cid = cars[i].cid;
            arrival_time = cars[i].arrival_time;
            break;
        }
    }

    // log arrival time
    logEvents(arrival_time, cid, dir.dir_original, dir.dir_target, 0);

    usleep(2000000); // 2 second stop at stop sign

    int direction_num = dir_to_num(dir.dir_original);

    if (direction_num == 0) pthread_mutex_lock(&head_of_line_North);
    else if (direction_num == 1) pthread_mutex_lock(&head_of_line_East);
    else if (direction_num == 2) pthread_mutex_lock(&head_of_line_South);
    else if (direction_num == 3) pthread_mutex_lock(&head_of_line_West);

int done;
do {
    pthread_mutex_lock(&arrival_lock);
    done = 1;
    for (int i = 0; i < num_cars; i++) {
        if (cars[i].arrival_time < arrival_time && cars[i].arrived && cars[i].crossing && !cars[i].exited) {
            done = 0;
            break;
        }
    }
    pthread_mutex_unlock(&arrival_lock);
    if (!done) {
        usleep(100000); 
        }// sleep for 100ms before checking again
    } while (!done);

    if (direction_num == 0) pthread_mutex_unlock(&head_of_line_North);
    else if (direction_num == 1) pthread_mutex_unlock(&head_of_line_East);
    else if (direction_num == 2) pthread_mutex_unlock(&head_of_line_South);
    else if (direction_num == 3) pthread_mutex_unlock(&head_of_line_West);

    //reader writer problem, reader count for each direction
    pthread_mutex_lock(&read_lock[direction_num]);
    reader_count[direction_num]++;
    if (reader_count[direction_num] == 1) {
        pthread_mutex_lock(&write_lock[direction_num]);
    }
    pthread_mutex_unlock(&read_lock[direction_num]);

    pthread_mutex_lock(&arrival_lock);
    cars[cid-1].arrived = 1; // 0 based index
    pthread_mutex_unlock(&arrival_lock);

}

void CrossIntersection(directions dir) {
  int direction_num = dir_to_num(dir.dir_original);
  int crossing_time = get_crossing_time(dir.dir_original, dir.dir_target);
  double arrival_time = 0.0;
  int cid = 0;
  
  for (int i = 0; i < num_cars; i++) {
    if (cars[i].dir.dir_original == dir.dir_original && cars[i].dir.dir_target == dir.dir_target) {
        arrival_time = cars[i].arrival_time;
        cid = cars[i].cid;
        break;
    }
  }

  double start_time = arrival_time + 2.0; // stops at stop sign for 2 seconds
  // log crossing
  logEvents(start_time, cid, dir.dir_original, dir.dir_target, 1);
  

  // sw cross 4 and 5 are shared with drive straight and with South intersection
  // straight cross 3 and 5 are shared with left right and with South intersection
  // NE cross 1 shared with cirlceSWCross5
    if (dir.dir_original == '^' && dir.dir_target == '<') { // north left turn
        sem_wait(&collision_circles_sema[WEST_INTERSECTION]);
        sem_wait(&collision_circles_sema[NWCROSS1]);
        sem_wait(&collision_circles_sema[NWCROSS2]);
        sem_wait(&collision_circles_sema[NWCROSS3]);
        sem_wait(&collision_circles_sema[NWCROSS4]);
        sem_wait(&collision_circles_sema[SOUTH_INTERSECTION]);
    }

    if (dir.dir_original == '^' && dir.dir_target == '^') { // straight north
        sem_wait(&collision_circles_sema[SOUTH_INTERSECTION]);
        sem_wait(&collision_circles_sema[STRAIGHT_CROSS4]);
        sem_wait(&collision_circles_sema[NWCROSS4]);
        sem_wait(&collision_circles_sema[STRAIGHT_CROSS2]);
        sem_wait(&collision_circles_sema[STRAIGHT_CROSS1]);
        sem_wait(&collision_circles_sema[STRAIGHT_CROSS_NORTH]);
     }

    if (dir.dir_original == '^' && dir.dir_target == '>') { // north right turn
        sem_wait(&collision_circles_sema[SOUTH_INTERSECTION]);
        sem_wait(&collision_circles_sema[NECROSS0]);
    }
    if (dir.dir_original == 'v' && dir.dir_target == 'v') { // stragiht south
        sem_wait(&collision_circles_sema[NWCROSS1]);
    }
    if (dir.dir_original == '>' && dir.dir_target == '^') { // left turn north
        sem_wait(&collision_circles_sema[NWCROSS2]);
    }
    if (dir.dir_original == '<' && dir.dir_target == 'v') { // left turn south
        sem_wait(&collision_circles_sema[NWCROSS3]);
        sem_wait(&collision_circles_sema[STRAIGHT_CROSS2]);
    }
    if (dir.dir_original == '<' && dir.dir_target == '<') { // right turn south
        sem_wait(&collision_circles_sema[WEST_INTERSECTION]);
        sem_wait(&collision_circles_sema[STRAIGHT_CROSS1]);
    }
    if (dir.dir_original == '>' && dir.dir_target == '>') { // right stright east
        sem_wait(&collision_circles_sema[NWCROSS4]);
    }

    
  

  pthread_mutex_lock(&arrival_lock);
  for (int i = 0; i < num_cars; i++) {
    if (cars[i].dir.dir_original == dir.dir_original && cars[i].dir.dir_target == dir.dir_target) {
        cars[i].crossing = 1;
        break;
    }
  }
  pthread_mutex_unlock(&arrival_lock);
  usleep(crossing_time * 1000000); // crossing time in seconds
}

void ExitIntersection(directions dir) {
    int crossing_time = get_crossing_time(dir.dir_original, dir.dir_target);

    int cid = 0;
    double arrival_time = 0.0;
    for (int i = 0; i < num_cars; i++) {
        if (cars[i].dir.dir_original == dir.dir_original && cars[i].dir.dir_target == dir.dir_target) {
            cid = cars[i].cid;
            arrival_time = cars[i].arrival_time;
            break;
        }
    }

    double exit_time = arrival_time + 2.0 + crossing_time;

    //release semaphores for collision circles

  
     if (dir.dir_original == '^' && dir.dir_target == '<') { // north left turn
        sem_post(&collision_circles_sema[WEST_INTERSECTION]);
        sem_post(&collision_circles_sema[NWCROSS1]);
        sem_post(&collision_circles_sema[NWCROSS2]);
        sem_post(&collision_circles_sema[NWCROSS3]);
        sem_post(&collision_circles_sema[NWCROSS4]);
        sem_post(&collision_circles_sema[SOUTH_INTERSECTION]);
    }

    if (dir.dir_original == '^' && dir.dir_target == '^') { // straight north
        sem_post(&collision_circles_sema[SOUTH_INTERSECTION]);
        sem_post(&collision_circles_sema[STRAIGHT_CROSS4]);
        sem_post(&collision_circles_sema[NWCROSS4]);
        sem_post(&collision_circles_sema[STRAIGHT_CROSS2]);
        sem_post(&collision_circles_sema[STRAIGHT_CROSS1]);
        sem_post(&collision_circles_sema[STRAIGHT_CROSS_NORTH]);
     }

    if (dir.dir_original == '^' && dir.dir_target == '>') { // north right turn
        sem_post(&collision_circles_sema[SOUTH_INTERSECTION]);
        sem_post(&collision_circles_sema[NECROSS0]);
    }
    if (dir.dir_original == 'v' && dir.dir_target == 'v') { // stragiht south
        sem_post(&collision_circles_sema[NWCROSS1]);
    }
    if (dir.dir_original == '>' && dir.dir_target == '^') { // left turn north
        sem_post(&collision_circles_sema[NWCROSS2]);
    }
    if (dir.dir_original == '<' && dir.dir_target == 'v') { // left turn south
        sem_post(&collision_circles_sema[NWCROSS3]);
        sem_post(&collision_circles_sema[STRAIGHT_CROSS2]);
    }
    if (dir.dir_original == '<' && dir.dir_target == '<') { // right turn south
        sem_post(&collision_circles_sema[WEST_INTERSECTION]);
        sem_post(&collision_circles_sema[STRAIGHT_CROSS1]);
    }
    if (dir.dir_original == '>' && dir.dir_target == '>') { // right stright east
        sem_post(&collision_circles_sema[NWCROSS4]);
    }


    int direction_num = dir_to_num(dir.dir_original);
    pthread_mutex_lock(&read_lock[direction_num]);
    reader_count[direction_num]--;

    if (reader_count[direction_num] == 0) {
        pthread_mutex_unlock(&write_lock[direction_num]);
    }

    pthread_mutex_unlock(&read_lock[direction_num]);

    pthread_mutex_lock(&arrival_lock);
    for (int i = 0; i < num_cars; i++) {
        if (cars[i].dir.dir_original == dir.dir_original && cars[i].dir.dir_target == dir.dir_target) {
            cars[i].exited = 1;
            break;
        }
    }
    pthread_mutex_unlock(&arrival_lock);

    // log exit
    logEvents(exit_time, cid, dir.dir_original, dir.dir_target, 2);

}
int main(void) {
    
    printf("Starting Traffic Intersection Simulation\nRunning...\n\n");
    
    // initialize semaphore, only to be used with threads in this process, set value to 1
    for (int i = 0; i < collision_circles; i++) {
        sem_init(&collision_circles_sema[i], 0, 1);
    }

    for (int i = 0; i < 4; i++) {
        pthread_mutex_init(&read_lock[i], NULL);
        pthread_mutex_init(&write_lock[i], NULL);
    }

    //intialize cars with their directions and arrival times
    cars[0].cid = 1;
    cars[0].arrival_time = 1.1;
    cars[0].dir.dir_original = '^';
    cars[0].dir.dir_target = '^';

    cars[1].cid = 2;
    cars[1].arrival_time = 2.2;
    cars[1].dir.dir_original = '^';
    cars[1].dir.dir_target = '^';

    cars[2].cid = 3;
    cars[2].arrival_time = 3.3;
    cars[2].dir.dir_original = '^';
    cars[2].dir.dir_target = '<';

    cars[3].cid = 4;
    cars[3].arrival_time = 4.4;
    cars[3].dir.dir_original = 'v';
    cars[3].dir.dir_target = 'v';

    cars[4].cid = 5;
    cars[4].arrival_time = 5.5;
    cars[4].dir.dir_original = 'v';
    cars[4].dir.dir_target = '>';

    cars[5].cid = 6;
    cars[5].arrival_time = 6.6;
    cars[5].dir.dir_original = '^';
    cars[5].dir.dir_target = '^';

    cars[6].cid = 7;
    cars[6].arrival_time = 7.7;
    cars[6].dir.dir_original = '>';
    cars[6].dir.dir_target = '^';

    cars[7].cid = 8;
    cars[7].arrival_time = 8.8;
    cars[7].dir.dir_original = '<';
    cars[7].dir.dir_target = '^';


    for(int i = 0; i < num_cars; i++) {
        cars[i].arrived = 0;
        cars[i].crossing = 0;
        cars[i].exited = 0;
    }

    // create threads for each car
    for (int i = 0; i < num_cars; i++) {
        double delta_time = cars[i].arrival_time - current_time;
        if (delta_time > 0) {
            usleep(delta_time * 1000000); // sleep until the car arrives
            current_time = cars[i].arrival_time;
        }

        int *index = malloc(sizeof(int));
        *index = i;
        pthread_create(&cars[i].threadid, NULL, CarThread, index);
    }

    // wait for all threads to finish
    for (int i = 0; i < num_cars; i++) {
        pthread_join(cars[i].threadid, NULL);
    }

    // destroy semaphores and mutexes
    for (int i = 0; i < collision_circles; i++) {
        sem_destroy(&collision_circles_sema[i]);
    }

    for (int i = 0; i < 4; i++) {
        pthread_mutex_destroy(&read_lock[i]);
        pthread_mutex_destroy(&write_lock[i]);
    }

    // sorts the events by increasing time
    for (int i = 0; i < event_count; i++) {
        for (int j = i + 1; j < event_count; j++) {
            if (events[i].time > events[j].time) {
                eventLogger temp = events[i];
                events[i] = events[j];
                events[j] = temp;
            }
        }
    }

    // prints the events in order
    for(int i = 0; i < event_count; i++) {
        if (events[i].action == 0) {
            printf("Time %.1f: Car %d (%c %c) arriving\n", events[i].time, events[i].cid, events[i].dir_original, events[i].dir_target);
        } else if (events[i].action == 1) {
            printf("Time %.1f: Car %d (%c %c)         crossing\n", events[i].time, events[i].cid, events[i].dir_original, events[i].dir_target);
        } else if (events[i].action == 2) {
            printf("Time %.1f: Car %d (%c %c)                   exiting\n", events[i].time, events[i].cid, events[i].dir_original, events[i].dir_target);
        }
    }

    return 0;
}
