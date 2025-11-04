//==--- tools/clang-check/ClangInterpreter.cpp - Clang Interpreter tool --------------===//
//===----------------------------------------------------------------------===//
#include <stdio.h>
#include <cstdint>

#include "clang/AST/ASTConsumer.h"
#include "clang/AST/Decl.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/FrontendAction.h"
#include "clang/Tooling/Tooling.h"

using namespace clang;

class InterpreterVisitor;

class StackFrame {
   /// StackFrame maps Variable Declaration to Value
   /// Which are either integer or addresses (represented using heap indices)
   std::map<Decl*, int> mVars;
   std::map<Stmt*, int> mExprs;
   /// The current stmt
   Stmt * mPC;
   /// The return value of the function
   int mRetVal;
   /// Whether the function has returned
   bool mIsReturn;
public:
   StackFrame() : mVars(), mExprs(), mPC(), mRetVal(0), mIsReturn(false) {
   }

   void bindDecl(Decl* decl, int val) {
      mVars[decl] = val;
   }
   int getDeclVal(Decl * decl) {
      assert (mVars.find(decl) != mVars.end());
      return mVars.find(decl)->second;
   }
   void bindStmt(Stmt * stmt, int val) {
	   mExprs[stmt] = val;
   }
   int getStmtVal(Stmt * stmt) {
	   assert(mExprs.find(stmt) != mExprs.end());
	   return mExprs[stmt];
   }
   void setPC(Stmt * stmt) {
	   mPC = stmt;
   }
   Stmt * getPC() {
	   return mPC;
   }
   void setRetVal(int val) {
	   mRetVal = val;
   }
   int getRetVal() {
	   return mRetVal;
   }
   void setReturn() {
	   mIsReturn = true;
   }
   bool isReturn() {
	   return mIsReturn;
   }
};

/// Heap maps address to a value
class Heap {
   std::vector<int> mHeap;
public:
   Heap() : mHeap() {}

   int Malloc(int size) {
      int addr = mHeap.size();
      mHeap.resize(addr + size, 0);
      return addr;
   }

   void Update(int addr, int val) {
      assert(addr >= 0 && addr < (int)mHeap.size());
      mHeap[addr] = val;
   }

   int get(int addr) {
      assert(addr >= 0 && addr < (int)mHeap.size());
      return mHeap[addr];
   }
};

class Environment {
   std::vector<StackFrame> mStack;

   FunctionDecl * mFree;				/// Declartions to the built-in functions
   FunctionDecl * mMalloc;
   FunctionDecl * mInput;
   FunctionDecl * mOutput;

   FunctionDecl * mEntry;

   std::map<Decl*, int> mGlobalVars;  /// Global variables
   std::map<StringRef, FunctionDecl*> mFunctions;  /// User-defined functions

   Heap mHeap;                      /// Heap for array storage
public:
   /// Get the declartions to the built-in functions
   Environment() : mStack(), mFree(NULL), mMalloc(NULL), mInput(NULL), mOutput(NULL), mEntry(NULL), mHeap() {
   }


   /// Initialize the Environment
   void init(TranslationUnitDecl * unit) {
	   for (TranslationUnitDecl::decl_iterator i =unit->decls_begin(), e = unit->decls_end(); i != e; ++ i) {
		   if (FunctionDecl * fdecl = dyn_cast<FunctionDecl>(*i) ) {
			   if (fdecl->getName().compare("FREE") == 0) mFree = fdecl;
			   else if (fdecl->getName().compare("MALLOC") == 0) mMalloc = fdecl;
			   else if (fdecl->getName().compare("GET") == 0) mInput = fdecl;
			   else if (fdecl->getName().compare("PRINT") == 0) mOutput = fdecl;
			   else if (fdecl->getName().compare("main") == 0) mEntry = fdecl;
			   else {
				   if (fdecl->hasBody()) {
					   mFunctions[fdecl->getName()] = fdecl;
				   } else if (mFunctions.find(fdecl->getName()) == mFunctions.end()) {
					   mFunctions[fdecl->getName()] = fdecl;
				   }
			   }
		   } else if (VarDecl * vardecl = dyn_cast<VarDecl>(*i)) {
			   initGlobal(vardecl);
		   }
	   }
	   mStack.push_back(StackFrame());
   }

   FunctionDecl * getEntry() {
	   return mEntry;
   }

   void integer(IntegerLiteral *literal) {
	   mStack.back().setPC(literal);
	   mStack.back().bindStmt(literal, literal->getValue().getSExtValue());
   }

   void binop(BinaryOperator *bop) {
	   Expr * left = bop->getLHS();
	   Expr * right = bop->getRHS();

	   if (bop->isAssignmentOp()) {
		   int val = mStack.back().getStmtVal(right);
		   mStack.back().bindStmt(left, val);

		   if (ArraySubscriptExpr * arrayExpr = dyn_cast<ArraySubscriptExpr>(left)) {
			   Expr * base = arrayExpr->getBase();
			   Expr * index = arrayExpr->getIdx();
			   int baseAddr = mStack.back().getStmtVal(base);
			   int indexVal = mStack.back().getStmtVal(index);
			   int heapAddr = baseAddr + indexVal;
			   mHeap.Update(heapAddr, val);
		   } else if (DeclRefExpr * declexpr = dyn_cast<DeclRefExpr>(left)) {
			   Decl * decl = declexpr->getFoundDecl();
			   bindDecl(decl, val);
		   } else if (UnaryOperator * uop = dyn_cast<UnaryOperator>(left)) {
			   Expr * ptrExpr = uop->getSubExpr();
			   int addr = mStack.back().getStmtVal(ptrExpr);
			   mHeap.Update(addr, val);
		   }
	   }
	   else if (bop->isComparisonOp()) {
		   int leftVal = mStack.back().getStmtVal(left);
		   int rightVal = mStack.back().getStmtVal(right);
		   int result = 0;

		   switch (bop->getOpcode()) {
			   case BO_LT:
				   result = (leftVal < rightVal) ? 1 : 0;
				   break;
			   case BO_GT:
				   result = (leftVal > rightVal) ? 1 : 0;
				   break;
			   case BO_LE:
				   result = (leftVal <= rightVal) ? 1 : 0;
				   break;
			   case BO_GE:
				   result = (leftVal >= rightVal) ? 1 : 0;
				   break;
			   case BO_EQ:
				   result = (leftVal == rightVal) ? 1 : 0;
				   break;
			   case BO_NE:
				   result = (leftVal != rightVal) ? 1 : 0;
				   break;
			   default:
				   break;
		   }

		   mStack.back().bindStmt(bop, result);
	   }
	   else {
		   int leftVal = mStack.back().getStmtVal(left);
		   int rightVal = mStack.back().getStmtVal(right);
		   int result = 0;

		   switch (bop->getOpcode()) {
			   case BO_Add:
				   result = leftVal + rightVal;
				   break;
			   case BO_Sub:
				   result = leftVal - rightVal;
				   break;
			   case BO_Mul:
				   result = leftVal * rightVal;
				   break;
			   case BO_Div:
				   result = leftVal / rightVal;
				   break;
			   case BO_Rem:
				   result = leftVal % rightVal;
				   break;
			   default:
				   break;
		   }

		   mStack.back().bindStmt(bop, result);
	   }
   }

   void unaryop(UnaryOperator * uop) {
	   Expr * expr = uop->getSubExpr();

	   switch (uop->getOpcode()) {
		   case UO_Minus: {
			   int val = mStack.back().getStmtVal(expr);
			   int result = -val;
			   mStack.back().bindStmt(uop, result);
			   break;
		   }
		   case UO_Deref: {
			   int addr = mStack.back().getStmtVal(expr);
			   int val = mHeap.get(addr);
			   mStack.back().bindStmt(uop, val);
			   break;
		   }
		   default:
			   break;
	   }
   }

   void ifstmt(IfStmt * ifstmt, InterpreterVisitor * visitor);
   void whilestmt(WhileStmt * whilestmt, InterpreterVisitor * visitor);
   void forstmt(ForStmt * forstmt, InterpreterVisitor * visitor);

   void array(ArraySubscriptExpr * arrayExpr) {
	   Expr * base = arrayExpr->getBase();
	   Expr * index = arrayExpr->getIdx();
	   int baseAddr = mStack.back().getStmtVal(base);
	   int indexVal = mStack.back().getStmtVal(index);
	   int heapAddr = baseAddr + indexVal;
	   int value = mHeap.get(heapAddr);
	   mStack.back().bindStmt(arrayExpr, value);
   }

   void decl(DeclStmt * declstmt) {
	   for (DeclStmt::decl_iterator it = declstmt->decl_begin(), ie = declstmt->decl_end();
			   it != ie; ++ it) {
		   Decl * decl = *it;
		   if (VarDecl * vardecl = dyn_cast<VarDecl>(decl)) {
			   QualType type = vardecl->getType();

			   if (type->isArrayType()) {
				   const ConstantArrayType * arrayType =
					   dyn_cast<ConstantArrayType>(type.getTypePtr());
				   int arraySize = arrayType->getSize().getSExtValue();
				   int heapAddr = mHeap.Malloc(arraySize);
				   mStack.back().bindDecl(vardecl, heapAddr);
			   } else {
				   int initVal = 0;
				   if (vardecl->hasInit()) {
					   Expr * init = vardecl->getInit();
					   initVal = mStack.back().getStmtVal(init);
				   }
				   mStack.back().bindDecl(vardecl, initVal);
			   }
		   }
	   }
   }
   void declref(DeclRefExpr * declref) {
	   mStack.back().setPC(declref);
	   if (declref->getType()->isIntegerType() ||
	       declref->getType()->isArrayType() ||
	       declref->getType()->isPointerType()) {
		   Decl* decl = declref->getFoundDecl();
		   int val = getDeclVal(decl);
		   mStack.back().bindStmt(declref, val);
	   } else if (declref->getType()->isFunctionType()) {
		   mStack.back().bindStmt(declref, 0);
	   }
   }

   void cast(CastExpr * castexpr) {
	   mStack.back().setPC(castexpr);
	   Expr * expr = castexpr->getSubExpr();
	   if (castexpr->getType()->isIntegerType() || castexpr->getType()->isPointerType()) {
		   int val = mStack.back().getStmtVal(expr);
		   mStack.back().bindStmt(castexpr, val);
	   }
   }

   void paren(ParenExpr * parenExpr) {
	   Expr * expr = parenExpr->getSubExpr();
	   int val = mStack.back().getStmtVal(expr);
	   mStack.back().bindStmt(parenExpr, val);
   }

   void unaryExprOrTypeTrait(UnaryExprOrTypeTraitExpr * uett) {
	   QualType type = uett->getTypeOfArgument();
	   if (uett->getKind() == UETT_SizeOf) {
		   // HACK: only int or pointer, the pointer is int in this interpreter
		   if (type->isIntegerType() || type->isPointerType()) {
			   mStack.back().bindStmt(uett, 1);
		   }
	   }
   }

   /// Support Function Call
   FunctionDecl* call(CallExpr * callexpr) {
	   mStack.back().setPC(callexpr);
	   int val = 0;
	   FunctionDecl * callee = callexpr->getDirectCallee();
	   if (callee == mInput) {
		  llvm::errs() << "Please Input an Integer Value : ";
		  int temp = 0;
		  scanf("%d", &temp);
		  val = temp;

		  mStack.back().bindStmt(callexpr, val);
		  return nullptr;
	   } else if (callee == mOutput) {
		   Expr * decl = callexpr->getArg(0);
		   val = mStack.back().getStmtVal(decl);
		   llvm::errs() << val;
		   return nullptr;
	   } else if (callee == mMalloc) {
		   Expr * sizeExpr = callexpr->getArg(0);
		   int size = mStack.back().getStmtVal(sizeExpr);
		   int addr = mHeap.Malloc(size);
		   mStack.back().bindStmt(callexpr, addr);
		   return nullptr;
	   } else if (callee == mFree) {
		   return nullptr;
	   } else {
		   auto it = mFunctions.find(callee->getName());
		   assert(it != mFunctions.end());
		   return it->second;
	   }
   }

   void pushFrame(CallExpr * callexpr, FunctionDecl * callee) {
	   StackFrame frame;
	   assert(callee->param_size() == callexpr->getNumArgs());
	   for (unsigned i = 0; i < callexpr->getNumArgs(); i++) {
		   Expr * arg = callexpr->getArg(i);
		   ParmVarDecl * param = callee->getParamDecl(i);
		   int val = mStack.back().getStmtVal(arg);
		   frame.bindDecl(param, val);
	   }
	   mStack.push_back(frame);
   }

   void popFrame(CallExpr * callexpr) {
	   assert(isReturn());
	   int retval = mStack.back().getRetVal();
	   mStack.pop_back();
	   mStack.back().bindStmt(callexpr, retval);
   }

   void ret(ReturnStmt * retstmt) {
	   if (Expr * expr = retstmt->getRetValue()) {
		   int val = mStack.back().getStmtVal(expr);
		   mStack.back().setRetVal(val);
	   }
	   mStack.back().setReturn();
   }

   bool isReturn() {
	   return mStack.back().isReturn();
   }

   void setReturn() {
	   mStack.back().setReturn();
   }

private:
   void initGlobal(VarDecl * vardecl) {
	   int val = 0;
	   if (vardecl->hasInit()) {
		   if (IntegerLiteral * literal = dyn_cast<IntegerLiteral>(vardecl->getInit())) {
			   val = literal->getValue().getSExtValue();
		   }
	   }
	   mGlobalVars[vardecl] = val;
   }

   int getDeclVal(Decl * decl) {
	   if (mGlobalVars.find(decl) != mGlobalVars.end()) {
		   return mGlobalVars.find(decl)->second;
	   }
	   return mStack.back().getDeclVal(decl);
   }

   void bindDecl(Decl * decl, int val) {
	   if (mGlobalVars.find(decl) != mGlobalVars.end()) {
		   mGlobalVars.find(decl)->second = val;
	   } else {
		   mStack.back().bindDecl(decl, val);
	   }
   }
};

