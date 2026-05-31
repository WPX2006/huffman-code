#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <conio.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <dirent.h>
#include <fnmatch.h>
#endif

#define MAX_TREE_NODES 512
#define MAX_FILES_IN_PACK 128

typedef struct {
	char filename[256];
	long originalSize;
	long compressedSize;
	long dataOffset;
} PackedFileEntry;

typedef struct HuffNode {
	unsigned char b;
	long count;
	long parent, lch, rch;
	char bits[256];
} HuffNode;

HuffNode HuffTree[MAX_TREE_NODES];

static void TrimHufSuffix(char *dest, const char *src) {
	strcpy(dest, src);
	int len = strlen(dest);
	if (len > 4 && strcmp(dest + len - 4, ".huf") == 0)
		dest[len - 4] = 0;
}

long countCharacters(const char *fn, HuffNode tree[]) {
	FILE *f = fopen(fn, "rb");
	if (!f) return -1;
	for (int i = 0; i < MAX_TREE_NODES; i++) {
		tree[i].count = 0;
		tree[i].parent = tree[i].lch = tree[i].rch = -1;
		tree[i].bits[0] = 0;
	}
	unsigned char c;
	long len = 0;
	while (fread(&c, 1, 1, f) == 1) {
		tree[c].count++;
		len++;
	}
	fclose(f);
	return len;
}

void initHuff(HuffNode tree[]) {
	for (int i = 0; i < 256; i++)
		tree[i].b = (unsigned char)i;
}

int countNodes(HuffNode tree[]) {
	int n = 0;
	for (int i = 0; i < 256; i++)
		if (tree[i].count > 0) n++;
	if (n == 1) {
		for (int i = 0; i < 256; i++) {
			if (tree[i].count > 0) {
				for (int j = 0; j < 256; j++) {
					if (j != i && tree[j].count == 0) {
						tree[j].count = 1;
						n = 2;
						break;
					}
				}
				break;
			}
		}
	}
	return n;
}

void buildTree(HuffNode tree[], int n) {
	int m = 2 * n - 1;
	for (int i = n; i < m; i++) {
		long min1 = 0x7fffffff, min2 = 0x7fffffff;
		int p1 = -1, p2 = -1;
		for (int j = 0; j < i; j++) {
			if (tree[j].parent == -1) {
				if (tree[j].count < min1) {
					min2 = min1; p2 = p1;
					min1 = tree[j].count; p1 = j;
				} else if (tree[j].count < min2) {
					min2 = tree[j].count; p2 = j;
				}
			}
		}
		tree[i].count = min1 + min2;
		tree[i].lch = p1;
		tree[i].rch = p2;
		tree[i].parent = -1;          // 重要：新内部节点父指针置 -1
		tree[p1].parent = i;
		tree[p2].parent = i;
	}
}

void encode(HuffNode tree[], int n) {
	for (int i = 0; i < n; i++) {
		int cur = i, idx = 0;
		char tmp[256] = {0};
		while (tree[cur].parent != -1) {
			int p = tree[cur].parent;
			tmp[idx++] = (tree[p].lch == cur) ? '0' : '1';
			cur = p;
		}
		for (int k = 0; k < idx; k++)
			tree[i].bits[k] = tmp[idx - 1 - k];
		tree[i].bits[idx] = 0;
	}
}

// ====================== 压缩 ======================
void compressFile() {
	char fn[256];
	printf("请输入需要压缩的文件名：");
	fgets(fn, 256, stdin);
	fn[strcspn(fn, "\n")] = 0;
	
	long total = countCharacters(fn, HuffTree);
	if (total <= 0) { printf("文件打开失败！\n"); return; }
	initHuff(HuffTree);
	int n = countNodes(HuffTree);
	buildTree(HuffTree, n);
	encode(HuffTree, n);
	
	FILE *in = fopen(fn, "rb");
	char outfn[256];
	strcpy(outfn, fn); strcat(outfn, ".huf");
	FILE *out = fopen(outfn, "wb");
	
	fwrite(&total, sizeof(long), 1, out);
	fwrite(&n, sizeof(int), 1, out);
	for (int i = 0; i < n; i++) {
		fwrite(&HuffTree[i].b, 1, 1, out);
		fwrite(&HuffTree[i].count, sizeof(long), 1, out);
	}
	
	unsigned char buf = 0;
	int bitcnt = 0;
	unsigned char c;
	while (fread(&c, 1, 1, in) == 1) {
		char *code = HuffTree[c].bits;
		for (int i = 0; code[i]; i++) {
			buf <<= 1;
			if (code[i] == '1') buf |= 1;
			bitcnt++;
			if (bitcnt == 8) {
				fwrite(&buf, 1, 1, out);
				buf = 0; bitcnt = 0;
			}
		}
	}
	if (bitcnt > 0) {
		buf <<= (8 - bitcnt);
		fwrite(&buf, 1, 1, out);
	}
	
	fclose(in); fclose(out);
	printf("压缩完成：%s\n", outfn);
}

// ====================== 解压 ======================
void decompressFile() {
	char fn[256], outfn[256];
	printf("请输入要解压的 .huf 文件：");
	fgets(fn, 256, stdin);
	fn[strcspn(fn, "\n")] = 0;
	TrimHufSuffix(outfn, fn);
	
	FILE *in = fopen(fn, "rb");
	if (!in) { printf("打开失败！\n"); return; }
	
	long total;
	fread(&total, sizeof(long), 1, in);
	int n;
	fread(&n, sizeof(int), 1, in);
	
	memset(HuffTree, 0, sizeof(HuffTree));
	for (int i = 0; i < n; i++) {
		fread(&HuffTree[i].b, 1, 1, in);
		fread(&HuffTree[i].count, sizeof(long), 1, in);
		HuffTree[i].parent = HuffTree[i].lch = HuffTree[i].rch = -1;
		HuffTree[i].bits[0] = 0;
	}
	
	buildTree(HuffTree, n);
	encode(HuffTree, n);
	
	FILE *out = fopen(outfn, "wb");
	int root = 2 * n - 2;
	unsigned char byte = 0;
	int bitPos = 0;
	long cnt = 0;
	
	while (cnt < total) {
		int cur = root;
		while (cur >= n) {
			if (bitPos == 0) {
				if (fread(&byte, 1, 1, in) != 1) {
					printf("读取压缩数据失败！\n");
					fclose(in); fclose(out);
					return;
				}
				bitPos = 8;
			}
			bitPos--;
			int bit = (byte >> bitPos) & 1;
			cur = bit ? HuffTree[cur].rch : HuffTree[cur].lch;
		}
		fwrite(&HuffTree[cur].b, 1, 1, out);
		cnt++;
	}
	
	fclose(in); fclose(out);
	printf("解压成功：%s\n", outfn);
}

// ====================== 通配符======================
void expandWildcard(const char *pat, char list[][256], int *cnt) {
#ifdef _WIN32
	WIN32_FIND_DATA d;
	HANDLE h = FindFirstFile(pat, &d);
	if (h != INVALID_HANDLE_VALUE) {
		do {
			if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				strcpy(list[(*cnt)++], d.cFileName);
		} while (FindNextFile(h, &d));
		FindClose(h);
	}
#else
	DIR *dir = opendir(".");
	if (dir) {
		struct dirent *entry;
		while ((entry = readdir(dir)) != NULL) {
			if (fnmatch(pat, entry->d_name, 0) == 0) {
				strcpy(list[(*cnt)++], entry->d_name);
			}
		}
		closedir(dir);
	}
#endif
}

// ====================== 多文件打包 ======================
void packMultipleFilesToOne() {
	char packName[256];
	printf("请输入打包名称：");
	fgets(packName, 256, stdin);
	packName[strcspn(packName, "\n")] = 0;
	strcat(packName, ".pack.huf");
	
	char fileList[128][256] = {0};
	int fileCount = 0;
	char input[256];
	printf("输入文件，#结束：\n");
	while (1) {
		fgets(input, 256, stdin);
		input[strcspn(input, "\n")] = 0;
		if (!strcmp(input, "#")) break;
		if (strchr(input, '*') || strchr(input, '?'))
			expandWildcard(input, fileList, &fileCount);
		else {
			FILE *t = fopen(input, "rb");
			if (t) { fclose(t); strcpy(fileList[fileCount++], input); }
			else printf("文件不存在：%s\n", input);
		}
	}
	if (fileCount == 0) { printf("没有文件可打包！\n"); return; }
	
	FILE *out = fopen(packName, "wb");
	fwrite(&fileCount, sizeof(int), 1, out);
	PackedFileEntry entries[128] = {0};
	long entryPos = ftell(out);
	fwrite(entries, sizeof(PackedFileEntry), fileCount, out);
	
	for (int i = 0; i < fileCount; i++) {
		char *fname = fileList[i];
		long total = countCharacters(fname, HuffTree);
		if (total <= 0) continue;
		initHuff(HuffTree);
		int n = countNodes(HuffTree);
		buildTree(HuffTree, n);
		encode(HuffTree, n);
		
		long dataStart = ftell(out);
		fwrite(&total, sizeof(long), 1, out);
		fwrite(&n, sizeof(int), 1, out);
		for (int j = 0; j < n; j++) {
			fwrite(&HuffTree[j].b, 1, 1, out);
			fwrite(&HuffTree[j].count, sizeof(long), 1, out);
		}
		
		FILE *in = fopen(fname, "rb");
		unsigned char buf = 0;
		int bitcnt = 0;
		unsigned char c;
		while (fread(&c, 1, 1, in) == 1) {
			char *code = HuffTree[c].bits;
			for (int j = 0; code[j]; j++) {
				buf <<= 1;
				if (code[j] == '1') buf |= 1;
				bitcnt++;
				if (bitcnt == 8) {
					fwrite(&buf, 1, 1, out);
					buf = 0; bitcnt = 0;
				}
			}
		}
		if (bitcnt > 0) {
			buf <<= (8 - bitcnt);
			fwrite(&buf, 1, 1, out);
		}
		
		long dataEnd = ftell(out);
		strcpy(entries[i].filename, fname);
		entries[i].originalSize = total;
		entries[i].compressedSize = dataEnd - dataStart;
		entries[i].dataOffset = dataStart;
		fclose(in);
		printf("已打包：%s\n", fname);
	}
	
	fseek(out, entryPos, SEEK_SET);
	fwrite(entries, sizeof(PackedFileEntry), fileCount, out);
	fclose(out);
	printf("打包完成：%s (共 %d 个文件)\n", packName, fileCount);
}

// ====================== 多文件解包 ======================
void unpackPackedFile() {
	char packName[256];
	printf("请输入打包文件：");
	fgets(packName, 256, stdin);
	packName[strcspn(packName, "\n")] = 0;
	
	FILE *in = fopen(packName, "rb");
	if (!in) { printf("打开失败！\n"); return; }
	
	int fileCount;
	fread(&fileCount, sizeof(int), 1, in);
	PackedFileEntry entries[128] = {0};
	fread(entries, sizeof(PackedFileEntry), fileCount, in);
	
	for (int i = 0; i < fileCount; i++) {
		fseek(in, entries[i].dataOffset, SEEK_SET);
		long total;
		fread(&total, sizeof(long), 1, in);
		int n;
		fread(&n, sizeof(int), 1, in);
		
		memset(HuffTree, 0, sizeof(HuffTree));
		for (int j = 0; j < n; j++) {
			fread(&HuffTree[j].b, 1, 1, in);
			fread(&HuffTree[j].count, sizeof(long), 1, in);
			HuffTree[j].parent = HuffTree[j].lch = HuffTree[j].rch = -1;
		}
		
		buildTree(HuffTree, n);
		encode(HuffTree, n);
		
		FILE *out = fopen(entries[i].filename, "wb");
		if (!out) { printf("无法创建文件：%s\n", entries[i].filename); continue; }
		
		int root = 2 * n - 2;
		unsigned char byte = 0;
		int bitPos = 0;
		long cnt = 0;
		
		while (cnt < total) {
			int cur = root;
			while (cur >= n) {
				if (bitPos == 0) {
					if (fread(&byte, 1, 1, in) != 1) {
						printf("读取压缩数据失败！\n");
						fclose(in); fclose(out);
						return;
					}
					bitPos = 8;
				}
				bitPos--;
				int bit = (byte >> bitPos) & 1;
				cur = bit ? HuffTree[cur].rch : HuffTree[cur].lch;
			}
			fwrite(&HuffTree[cur].b, 1, 1, out);
			cnt++;
		}
		fclose(out);
		printf("已解压：%s\n", entries[i].filename);
	}
	fclose(in);
	printf("全部解压完成！\n");
}

int main() {
	int choose;
	while (1) {
		printf("\n===== 哈夫曼压缩工具 =====\n");
		printf("1. 单文件压缩\n");
		printf("2. 单文件解压\n");
		printf("3. 多文件打包\n");
		printf("4. 多文件解压\n");
		printf("0. 退出\n");
		printf("选择：");
		scanf("%d", &choose);
		getchar();
		
		if (choose == 1) compressFile();
		else if (choose == 2) decompressFile();
		else if (choose == 3) packMultipleFilesToOne();
		else if (choose == 4) unpackPackedFile();
		else if (choose == 0) break;
		else printf("无效选择！\n");
	}
	return 0;
}
