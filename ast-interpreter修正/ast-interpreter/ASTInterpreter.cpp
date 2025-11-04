//==--- tools/clang-check/ClangInterpreter.cpp - Clang Interpreter tool --------------===//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTConsumer.h"
#include "clang/AST/EvaluatedExprVisitor.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/FrontendAction.h"
#include "clang/Tooling/Tooling.h"

using namespace clang;

#include "Environment.h"

class InterpreterVisitor : 
   public EvaluatedExprVisitor<InterpreterVisitor> {
public:
   explicit InterpreterVisitor(const ASTContext &context, Environment * env)
   : EvaluatedExprVisitor(context), mEnv(env) {}
   virtual ~InterpreterVisitor() {}

   virtual void VisitUnaryOperator(UnaryOperator * uop) {
      VisitStmt(uop);
      mEnv->unaryop(uop);
   }
   virtual void VisitBinaryOperator (BinaryOperator * bop) {
	   VisitStmt(bop);
	   Visit(bop->getLHS());
	   Visit(bop->getRHS());
	   mEnv->binop(bop);
   }
   virtual void VisitIntegerLiteral(IntegerLiteral * literal) {
	   VisitStmt(literal);
	   mEnv->integer(literal);
   }
   virtual void VisitIfStmt(IfStmt * ifstmt) {
      mEnv->ifstmt(ifstmt, this);
   }
   virtual void VisitWhileStmt(WhileStmt * whilestmt) {
      mEnv->whilestmt(whilestmt, this);
   }
   virtual void VisitForStmt(ForStmt * forstmt) {
      mEnv->forstmt(forstmt, this);
   }
   virtual void VisitArraySubscriptExpr(ArraySubscriptExpr * array) {
      VisitStmt(array);
      Visit(array->getBase());
      Visit(array->getIdx());
      mEnv->array(array);
   }
   virtual void VisitDeclRefExpr(DeclRefExpr * expr) {
	   VisitStmt(expr);
	   mEnv->declref(expr);
   }
   virtual void VisitCastExpr(CastExpr * expr) {
	   VisitStmt(expr);
	   Visit(expr->getSubExpr());
	   mEnv->cast(expr);
   }
   virtual void VisitParenExpr(ParenExpr * paren) {
	   VisitStmt(paren);
	   Visit(paren->getSubExpr());
	   mEnv->paren(paren);
   }
   virtual void VisitUnaryExprOrTypeTraitExpr(UnaryExprOrTypeTraitExpr * uett) {
	   VisitStmt(uett);
	   mEnv->unaryExprOrTypeTrait(uett);
   }
   virtual void VisitCallExpr(CallExpr * call) {
	   VisitStmt(call);
	   for (unsigned i = 0; i < call->getNumArgs(); i++) {
		   Visit(call->getArg(i));
	   }

	   FunctionDecl * callee = mEnv->call(call);

	   if (callee != nullptr) {
		   mEnv->pushFrame(call, callee);
		   Stmt * body = callee->getBody();
		   Visit(body);

		   if (!mEnv->isReturn() && callee->getReturnType()->isVoidType()) {
			   mEnv->setReturn();
		   }

		   mEnv->popFrame(call);
	   }
   }
   virtual void VisitReturnStmt(ReturnStmt * retstmt) {
	   if (Expr * expr = retstmt->getRetValue()) {
		   Visit(expr);
	   }
	   mEnv->ret(retstmt);
   }
   virtual void VisitDeclStmt(DeclStmt * declstmt) {
	   for (DeclStmt::decl_iterator it = declstmt->decl_begin(), ie = declstmt->decl_end();
			   it != ie; ++it) {
		   Decl * decl = *it;
		   if (VarDecl * vardecl = dyn_cast<VarDecl>(decl)) {
			   if (vardecl->hasInit()) {
				   Expr * init = vardecl->getInit();
				   Visit(init);
			   }
		   }
	   }
	   mEnv->decl(declstmt);
   }

   virtual void VisitCompoundStmt(CompoundStmt * compound) {
	   for (CompoundStmt::body_iterator it = compound->body_begin(), ie = compound->body_end();
			   it != ie; ++it) {
		   Visit(*it);
		   if (mEnv->isReturn()) {
			   break;
		   }
	   }
   }

private:
   Environment * mEnv;
};

class InterpreterConsumer : public ASTConsumer {
public:
   explicit InterpreterConsumer(const ASTContext& context) : mEnv(),
   	   mVisitor(context, &mEnv) {
   }
   virtual ~InterpreterConsumer() {}

   virtual void HandleTranslationUnit(clang::ASTContext &Context) {
	   TranslationUnitDecl * decl = Context.getTranslationUnitDecl();
	   mEnv.init(decl);

	   FunctionDecl * entry = mEnv.getEntry();
	   mVisitor.VisitStmt(entry->getBody());
  }
private:
   Environment mEnv;
   InterpreterVisitor mVisitor;
};

void Environment::ifstmt(IfStmt * ifstmt, InterpreterVisitor * visitor) {
	Expr * cond = ifstmt->getCond();
	visitor->Visit(cond);
	int condVal = mStack.back().getStmtVal(cond);

	if (condVal) {
		Stmt * thenStmt = ifstmt->getThen();
		visitor->Visit(thenStmt);
	} else {
		if (Stmt * elseStmt = ifstmt->getElse()) {
			visitor->Visit(elseStmt);
		}
	}
}

void Environment::whilestmt(WhileStmt * whilestmt, InterpreterVisitor * visitor) {
	Expr * cond = whilestmt->getCond();
	Stmt * body = whilestmt->getBody();

	while (true) {
		visitor->Visit(cond);
		int condVal = mStack.back().getStmtVal(cond);

		if (!condVal) {
			break;
		}

		visitor->Visit(body);

		if (isReturn()) {
			break;
		}
	}
}

void Environment::forstmt(ForStmt * forstmt, InterpreterVisitor * visitor) {
	Stmt * init = forstmt->getInit();
	Expr * cond = forstmt->getCond();
	Expr * inc = forstmt->getInc();
	Stmt * body = forstmt->getBody();

	if (init) {
		visitor->Visit(init);
	}

	while (true) {
		if (cond) {
			visitor->Visit(cond);
			int condVal = mStack.back().getStmtVal(cond);
			if (!condVal) {
				break;
			}
		}

		if (body) {
			visitor->Visit(body);
		}

		if (isReturn()) {
			break;
		}

		if (inc) {
			visitor->Visit(inc);
		}
	}
}

class InterpreterClassAction : public ASTFrontendAction {
public: 
  virtual std::unique_ptr<clang::ASTConsumer> CreateASTConsumer(
    clang::CompilerInstance &Compiler, llvm::StringRef InFile) {
    return std::unique_ptr<clang::ASTConsumer>(
        new InterpreterConsumer(Compiler.getASTContext()));
  }
};

int main (int argc, char ** argv) {
   if (argc > 1) {
       clang::tooling::runToolOnCode(std::unique_ptr<clang::FrontendAction>(new InterpreterClassAction), argv[1]);
   }
}
