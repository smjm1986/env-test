#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(int argc, char** argv) {
    int rank, size;
    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    // 預設矩陣大小為 4096 x 4096 (單一矩陣約 128MB)
    long N = 4096;
    if (argc > 1) {
        N = atol(argv[1]);
    }

    if (rank == 0) {
        double mem_per_matrix_mb = (double)(N * N * sizeof(double)) / (1024.0 * 1024.0);
        printf("=== MPICH 核心與記憶體壓力測試 ===\n");
        printf("總行程數 (Cores/Ranks): %d\n", size);
        printf("矩陣維度 (N x N)      : %ld x %ld\n", N, N);
        printf("單一完整矩陣記憶體    : %.2f MB\n", mem_per_matrix_mb);
        printf("開始分配記憶體並初始化...\n");
    }

    // 計算每個 Rank 分配到的列數 (處理無法整除的情況)
    long base_rows = N / size;
    long remainder = N % size;
    long local_rows = base_rows + (rank < remainder ? 1 : 0);

    // 分配記憶體：
    // 矩陣 B 完整存在於每個 Rank 中 (增加記憶體壓力)
    // 矩陣 A 與 C 則依列數切分存放在各個 Rank
    double *A_local = (double*)malloc(local_rows * N * sizeof(double));
    double *B = (double*)malloc(N * N * sizeof(double));
    double *C_local = (double*)malloc(local_rows * N * sizeof(double));
    double *A_full = NULL;
    double *C_full = NULL;

    if (!A_local || !B || !C_local) {
        fprintf(stderr, "[Rank %d] 記憶體分配失敗！請調小矩陣維度 N。\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    // 初始化 B 矩陣 (所有 Rank 都需要)
    for (long i = 0; i < N * N; i++) {
        B[i] = 1.0001;
    }

    // Rank 0 負責初始化完整的 A 與 C 矩陣
    if (rank == 0) {
        A_full = (double*)malloc(N * N * sizeof(double));
        C_full = (double*)malloc(N * N * sizeof(double));
        if (!A_full || !C_full) {
            fprintf(stderr, "[Rank 0] 主矩陣記憶體分配失敗！\n");
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
        for (long i = 0; i < N * N; i++) {
            A_full[i] = 0.9999;
        }
    }

    // 準備 Scatterv 與 Gatherv 的參數
    int *sendcounts = NULL;
    int *displs = NULL;
    if (rank == 0) {
        sendcounts = (int*)malloc(size * sizeof(int));
        displs = (int*)malloc(size * sizeof(int));
        long offset = 0;
        for (int i = 0; i < size; i++) {
            long r = base_rows + (i < remainder ? 1 : 0);
            sendcounts[i] = r * N;
            displs[i] = offset;
            offset += sendcounts[i];
        }
    }

    MPI_Barrier(MPI_COMM_WORLD);
    double start_time = MPI_Wtime();

    // 1. 通訊壓力：將 A_full 分發給各個 Rank 的 A_local
    MPI_Scatterv(A_full, sendcounts, displs, MPI_DOUBLE,
                 A_local, local_rows * N, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    // 2. 通訊壓力：廣播矩陣 B
    MPI_Bcast(B, N * N, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    double comp_start = MPI_Wtime();

    // 3. CPU 與快取壓力：矩陣乘法運算 (調整迴圈順序 i-k-j 以優化快取命中率並維持高負載)
    for (long i = 0; i < local_rows * N; i++) {
        C_local[i] = 0.0;
    }
    for (long i = 0; i < local_rows; i++) {
        for (long k = 0; k < N; k++) {
            double a_ik = A_local[i * N + k];
            for (long j = 0; j < N; j++) {
                C_local[i * N + j] += a_ik * B[k * N + j];
            }
        }
    }

    double comp_end = MPI_Wtime();

    // 4. 通訊壓力：將計算結果收集回 Rank 0
    MPI_Gatherv(C_local, local_rows * N, MPI_DOUBLE,
                C_full, sendcounts, displs, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    double end_time = MPI_Wtime();

    if (rank == 0) {
        double total_time = end_time - start_time;
        double comp_time = comp_end - comp_start;
        // 矩陣乘法的浮點運算次數約為 2 * N^3
        double gflops = (2.0 * N * N * N) / (comp_time * 1e9);

        printf("=== 測試完成 ===\n");
        printf("總執行時間 (含 MPI 通訊): %.4f 秒\n", total_time);
        printf("純矩陣計算時間          : %.4f 秒\n", comp_time);
        printf("運算效能                : %.2f GFLOPS\n", gflops);
        printf("驗證數值 C[0][0]        : %f (預期約為 %f)\n", C_full[0], (double)N * 0.9999 * 1.0001);
        
        free(A_full);
        free(C_full);
        free(sendcounts);
        free(displs);
    }

    free(A_local);
    free(B);
    free(C_local);

    MPI_Finalize();
    return 0;
}
