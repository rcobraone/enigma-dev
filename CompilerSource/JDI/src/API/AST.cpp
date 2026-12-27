/**
 * @file  AST.cpp
 * @brief Source implementing a class that handles expression evaluation and type
 *        coercion via an AST.
 * 
 * @section License
 * 
 * Copyright (C) 2011-2014 Josh Ventura
 * This file is part of JustDefineIt.
 * 
 * JustDefineIt is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation, version 3 of the License, or (at your option) any later version.
 * 
 * JustDefineIt is distributed in the hope that it will be useful, but WITHOUT ANY 
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
 * PARTICULAR PURPOSE. See the GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License along with
 * JustDefineIt. If not, see <http://www.gnu.org/licenses/>.
**/

#include "AST.h"
#include <General/parse_basics.h>
#include <Storage/value_funcs.h>
#include <System/builtins.h>
#include <System/symbols.h>
#include <System/lex_buffer.h>
#include <Parser/context_parser.h>
#include <API/compile_settings.h>
#include <iostream>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <map>
#include <cerrno>
#include <climits>
#include <cstdint>

using namespace std;
using namespace jdip;
using namespace parse_bacics::visible;

#ifdef DEBUG_MODE
#define track(ct) ast->expression += ct + " "
#else
#define track(ct)
#endif

#include "AST_operator.h"

static inline string unescape(volatile const char* str, size_t len) {
  string res;

  if (str == nullptr || len == 0) {
    return res;
  }
 
  size_t begin = 0;
  size_t end = len;

  if (len >= 2 &&
      (str[0] == '"' || str[0] == '\'') &&
      str[len - 1] == str[0]) {
    begin = 1;
    end = len - 1;
  }

  //res.reserve(len);
  for (size_t i = begin; i < end; ++i) {
    if (str[i] == '\\') { 
      if (i + 1 >= end) {
        res.append(1, '\\'); 
        break; 
      } 
      unsigned int accum = 0;
      unsigned int digits = 0;     
      switch (str[++i]) {
        case '\\': res.append(1, '\\'); break;
        case '\"': res.append(1, '\"'); break;
        case '\'': res.append(1, '\''); break;
        case 'r':  res.append(1, '\r'); break;
        case 'n':  res.append(1, '\n'); break;
        case 't':  res.append(1, '\t'); break;
        
        case '0': case '1':
        case '2': case '3': case '4': case '5': case '6': case '7':
          for (accum = 0, digits = 0;
               i < end &&
               str[i] >= '0' &&
               str[i] <= '7' &&
                digits < 3;
               ++i) {
            accum <<= 3;
            accum += str[i] - '0';
            ++digits;
          }
          --i;
          res.append(1, static_cast<char>(
              static_cast<unsigned char>(accum)));
          break;
        
        case '\n': break;
        case '\r':
          if (i + 1 < end && str[i + 1] == '\n')
            ++i;
          break;
        default:   res.append(1, '\\');  --i; break;
      } 
  }
    else 
      res.append(1, str[i]);
      }
  return res;
 }

inline long parselong(const string& s) {
  uint32_t res = 0;

  for (size_t i = 0; i < s.length(); ++i) {
    res = (res << 8) |
          static_cast<uint32_t>(
              static_cast<unsigned char>(s[i]));
  }

  const int64_t signed_res =
      (res <= static_cast<uint32_t>(INT32_MAX))
          ? static_cast<int64_t>(res)
          : static_cast<int64_t>(res) - (INT64_C(1) << 32);

  return static_cast<long>(signed_res);
}

namespace jdip
{
  AST_Builder::AST_Builder(context_parser *ctp): cparse(ctp), search_scope(NULL) {}
  
  AST_Node* AST_Builder::parse_expression(AST* ast, token_t &token, int prec_min) {
    string ct;
    AST_Node *myroot = NULL;
    AST_TYPE at = AT_BINARYOP;
    
    bool read_next = false; // True at the end of this switch if the next token has already been read.
    bool handled_basics = false; // True at the end of this switch if the basic token info was already read in.
    switch (token.type)
    {
      case TT_DECFLAG: case TT_CLASS: case TT_STRUCT: case TT_ENUM: case TT_UNION: case TT_EXTERN: {
          full_type ft = cparse->read_type(token, search_scope); // Read the full set of declarators
          track(ft.toString());
          myroot = new AST_Node_Type(ft);
          token_basics(
              void(),
              myroot->filename = (const char*)token.file,
              myroot->linenum = token.linenum,
              myroot->pos = token.pos
            );
          handled_basics = read_next = true;
        } break;
      
      case TT_DECLARATOR: case TT_DEFINITION:
          at = AT_DEFINITION;
          myroot = new AST_Node_Definition(token.def, token.content.toString());
          track(myroot->content);
        break;
      
      case TT_IDENTIFIER: {
          if (search_scope) {
            string n(token.content.toString());
            definition *def = search_scope->look_up(n);
            if (def) {
              myroot = new AST_Node_Definition(def, token.content.toString());
              at = AT_DEFINITION;
            }
            else
              myroot = new AST_Node(token.content.toString(), at = AT_IDENTIFIER);
          }
          else
            myroot = new AST_Node(token.content.toString(), at = AT_IDENTIFIER);
          
          track(myroot->content);
        } break;
      
      case TT_OPERATORKW:
        token.report_error(cparse->herr,"Please refer to operators in their binary format; explicit use of operator functions not presently supported.");
        break;
      
      case TT_TYPENAME: {
        token = get_next_token();
        AST_Node* an = parse_expression(ast, token, precedence::scope);
        if (!an or (an->type != AT_DEFINITION && an->type != AT_SCOPE && an->type != AT_TYPE)) {
          token.report_error(cparse->herr, "Expected qualified identifier for type after `typename' token");
          delete an; return NULL;
        }
        // TODO: this token needs marked as a type, somehow. Probably by creating a child
        // of AST_Node_Type which stores an ast, and sets tp.def to arg_key::abstract.
        return an;
      }
      
      case TT_TEMPLATE:
        token = get_next_token();
        if (token.type != TT_DEFINITION and token.type != TT_IDENTIFIER) {
          token.report_errorf(cparse->herr, "Expected identifier to treat as template before %s");
          return NULL;
        }
        myroot = new AST_Node(token.content.toString(), at = AT_TEMPID);
        break;
      
      case TT_OPERATOR: case TT_TILDE: {
        ct = token.content.toString();
        symbol& op = symbols[ct];
        if (not(op.type & ST_UNARY_PRE)) {
          token.report_error(cparse->herr,"Operator cannot be used as unary prefix");
          return NULL;
        }
        track(ct);
        token = get_next_token();
        AST_Node* operand = parse_expression(ast, token, op.prec_unary_pre);
        if (!operand) {
          token.report_error(cparse->herr,
              "Expected operand after unary operator " + ct);
          return NULL;
        }
        myroot = new AST_Node_Unary(operand, ct, true);
        read_next = true;
      } break;
      
      case TT_GREATERTHAN: case TT_LESSTHAN: case TT_COLON:
        token.report_error(cparse->herr, ast->tt_greater_is_op? "Expected expression here before greater-than operator" : "Expected expression here before closing triangle bracket");
        return NULL;
      
      case TT_SCOPE:
          token.report_error(cparse->herr, "Unimplemented: global access '::'");
        return NULL;
      case TT_MEMBEROF:
          token.report_error(cparse->herr, "Unhandled (class::*) pointer");
        return NULL;
      
      case TT_LEFTPARENTH:
        track(string("("));
        token = get_next_token();
        myroot = parse_expression(ast, token, 0);
        if (myroot == NULL) return NULL;
        if (token.type != TT_RIGHTPARENTH) {
          token.report_errorf(cparse->herr, "Expected closing parenthesis here before %s");
          delete myroot;
          return NULL;
        }
        track(string(")"));
        if (myroot->type == AT_TYPE) {
          AST_Node_Type *ad = (AST_Node_Type*)myroot;
          token = get_next_token(); read_next = true;
          AST_Node* cast_operand =
              parse_expression(ast, token, symbols["(cast)"].prec_unary_pre);
          if (!cast_operand) {
            delete myroot;
            return NULL;
          }
          AST_Node_Cast *nr = new AST_Node_Cast(cast_operand);
          nr->cast_type.swap(ad->dec_type); nr->content = nr->cast_type.toString();
          delete myroot; myroot = nr;
          }
         else if (myroot->type == AT_DEFINITION &&
                  ((AST_Node_Definition*)myroot)->def &&
                  (((AST_Node_Definition*)myroot)->def->flags & DEF_TYPENAME)) {
          AST_Node_Definition *ad = (AST_Node_Definition*)myroot;
          token = get_next_token(); read_next = true;
          AST_Node* cast_operand =
              parse_expression(ast, token, symbols["(cast)"].prec_unary_pre);
          if (!cast_operand) {
            delete myroot;
            return NULL;
          }
          AST_Node_Cast *nr = new AST_Node_Cast(cast_operand);
          nr->cast_type.def = ad->def; nr->content = nr->cast_type.toString();
          delete myroot; myroot = nr;
        }
          
        handled_basics = true;
        break;
      
      case TT_LEFTBRACKET:
      case TT_LEFTBRACE: {	  
        AST_Node_Array* array = new AST_Node_Array();
        const auto closing_token =
            token.type == TT_LEFTBRACKET ? TT_RIGHTBRACKET : TT_RIGHTBRACE;       
        const auto other_closing_token = 
            token.type == TT_LEFTBRACKET ? TT_RIGHTBRACE : TT_RIGHTBRACKET;         
        token = get_next_token();
        while (token.type != closing_token && 
               token.type != other_closing_token && 
               token.type != TT_SEMICOLON && 
               token.type != TT_ENDOFCODE) { 
          AST_Node* n = parse_expression(ast, token, precedence::comma + 1);
          if (!n) {
            token.report_error(cparse->herr, "Expected expression for array element");
            FATAL_RETURN(array);
          }
          array->elements.push_back(n);
          if (token.type != TT_COMMA) {
            if (token.type == closing_token) break;
            token.report_errorf(cparse->herr, "Expected comma to separate array elements before %s");
            FATAL_RETURN(array); break;
          }
          else token = get_next_token();
        }
        if (token.type != closing_token) { 
          token.report_error(cparse->herr, "Expected matching closing bracket for array initializer"); 
          FATAL_RETURN(array); 
        }         
        at = AT_ARRAY;
        myroot = array;
      }
      break;
      
      case TT_NEW: {
        token = get_next_token();
        AST_Node_new* ann = new AST_Node_new();
        if (token.type == TT_LEFTPARENTH) {
          track(string("("));
          ann->position = parse_expression(ast, token, 0);
          if (ann->position == NULL) {
            delete ann;
            return NULL;
          }
          if (token.type != TT_RIGHTPARENTH) {
            token.report_errorf(cparse->herr, "Expected closing bracket for array allocation before %s"); 
            delete ann; return NULL;
          }
          track(string(")"));
          token = get_next_token();
        }
        ann->alloc_type = cparse->read_type(token, search_scope);
        
        bool stillgoing = true;
        while (token.type == TT_OPERATOR) {
          if (token.content.len != 1 or *token.content.str != '*') {
            stillgoing = false;
            break;
          }        
          else
          {
            ann->alloc_type.refs.push(ref_stack::RT_POINTERTO);
            token = get_next_token();
		  }
        }
        
        if (stillgoing and token.type == TT_LEFTBRACKET) {
          track(string("["));
          token = get_next_token();
          ann->bound = parse_expression(ast, token, 0);
          if (ann->bound == NULL) {
            delete ann;
            return NULL;
          }
          if (token.type != TT_RIGHTBRACKET) {
            token.report_errorf(cparse->herr, "Expected closing parenthesis for placement new here before %s");
            delete ann; return NULL;
          }
          track(string("]"));
          token = get_next_token();
        }
        
        myroot = ann;
      } break;
      
      case TT_DELETE: {
        token = get_next_token();
        bool is_array = token.type == TT_LEFTBRACKET;
        if (is_array) {
          if ((token = get_next_token()).type != TT_RIGHTBRACKET) {
            token.report_errorf(cparse->herr, "Brackets to operator delete[] should be empty; expected right bracket before %s");
            return NULL;
          }
        }
        AST_Node* operand =
            parse_expression(ast, token, precedence::unary_pre);
        if (!operand) {
          token.report_error(cparse->herr,
              "Expected expression after delete operator");
          return NULL;
        }
        myroot = new AST_Node_delete(operand, is_array);
      } break;
      
      case TT_COMMA:
      case TT_SEMICOLON:
        token.report_errorf(cparse->herr, "Expected expression before %s");
        return NULL;
      
      case TT_STRINGLITERAL: myroot = new AST_Node(unescape(token.content.str, token.content.len), at = AT_STRLITERAL);
                             track(token.content.toString()); break;
      case TT_CHARLITERAL:   myroot = new AST_Node(unescape(token.content.str, token.content.len), at = AT_CHRLITERAL);
                             track(token.content.toString()); break;
      
      case TT_DECLITERAL: myroot = new AST_Node(token.content.toString(), at = AT_DECLITERAL);
                          track(myroot->content); break;
      case TT_HEXLITERAL: myroot = new AST_Node(token.content.toString(), at = AT_HEXLITERAL);
                          track(myroot->content); break;
      case TT_OCTLITERAL: myroot = new AST_Node(token.content.toString(), at = AT_OCTLITERAL);
                          track(myroot->content); break;
      
      case TT_DECLTYPE:
          token.report_error(cparse->herr, "Unimplemented: `decltype'.");
        return NULL;
      case TT_TYPEID:
          token.report_error(cparse->herr, "Unimplemented: `typeid'.");
        return NULL;
      
      case TT_NOEXCEPT:
          token.report_error(cparse->herr, "Unimplemented: `noexcept'.");
        return NULL;
      
      /* ISEMPTY and SIZEOF */ {
          bool not_result;
          if (true) {
            case TT_ISEMPTY: not_result = true; track(string("isempty"));
          } else {
            case TT_SIZEOF: not_result = false; track(string("sizeof"));
          }
          if (true)
          token = get_next_token();
          if (token.type == TT_LEFTPARENTH) {
              token = get_next_token(); track(string("(")); 
              full_type ft = cparse->read_fulltype(token, search_scope);
              if (token.type != TT_RIGHTPARENTH) { 
                token.report_errorf(cparse->herr, "Expected closing parenthesis to sizeof before %s");
                return NULL; 
              } 
              track(string(")")); 
              myroot = new AST_Node_sizeof(new AST_Node_Type(ft), not_result); 
              token = get_next_token();
          }
          else {
            AST_Node* sizeof_operand =
                parse_expression(ast, token, precedence::unary_pre);
            if (!sizeof_operand) {
              token.report_error(cparse->herr, "Expected operand after sizeof");
              return NULL;
            }
            myroot = new AST_Node_sizeof(sizeof_operand, not_result);
          }           
          at = AT_UNARY_PREFIX;
          read_next = true;
      } break;
      
      /* Mixed cast types */ {
        AST_Node_Cast::cast_modes mode;
        while (false) {
          case TT_CONST_CAST:        mode = AST_Node_Cast::CM_CONST; break;
          case TT_STATIC_CAST:       mode = AST_Node_Cast::CM_STATIC; break;
          case TT_DYNAMIC_CAST:      mode = AST_Node_Cast::CM_DYNAMIC; break;
          case TT_REINTERPRET_CAST:  mode = AST_Node_Cast::CM_REINTERPRET; break;
        }
        token = get_next_token();
        if (token.type != TT_LESSTHAN) {
          token.report_error(cparse->herr, "Expected `< type-id >' following cast mode specifier");
          return NULL;
        }
        token = get_next_token();
        full_type casttype = cparse->read_fulltype(token, search_scope);
        
        if (!casttype.def) return NULL;
        if (token.type != TT_GREATERTHAN){
          token.report_errorf(cparse->herr, "Expected closing triangle bracket to cast type before %s");
          return NULL;
        }
        token = get_next_token();
        if (token.type != TT_LEFTPARENTH) {
          token.report_errorf(cparse->herr, "Expected opening parenthesis for cast expression before %s");
          return NULL;
        }
        token = get_next_token();
        AST_Node* operand = parse_expression(ast, token, 0);
        if (!operand) {
          token.report_error(cparse->herr,
              "Expected expression inside cast");
          return NULL;
        }        
        if (token.type != TT_RIGHTPARENTH) {
          token.report_errorf(cparse->herr, "Expected closing parenthesis for cast expression before %s");
          delete operand;
          return NULL;
        }
        myroot = new AST_Node_Cast(operand, casttype, mode);
        token = get_next_token();        
        break;
      }
      
      case TT_ALIGNOF:
          token.report_error(cparse->herr, "Unimplemented: `alignof'.");
        return NULL;
      
      case TT_ELLIPSIS:
      case TT_RIGHTPARENTH: case TT_RIGHTBRACKET: case TT_RIGHTBRACE:
        // Overflow; same error.
      case TT_NAMESPACE: case TT_ENDOFCODE: case TT_TYPEDEF: case TT_ASM:
      case TT_USING: case TT_PUBLIC: case TT_PRIVATE: case TT_PROTECTED: case TT_FRIEND:
      case TT_ALIGNAS: case TT_AUTO: case TT_CONSTEXPR: case TT_STATIC_ASSERT:
      #include <User/token_cases.h>
        token.report_errorf(cparse->herr, "Expected expression before %s");
        return NULL;
      
      case TTM_CONCAT: case TTM_TOSTRING: token.report_error(cparse->herr, "Illogical token type returned!");
        return NULL;
      case TT_INVALID: default: token.report_error(cparse->herr, "Invalid token type returned!");
        return NULL;
    }
    if (!myroot) {
      return NULL;
    }
    
    if (!handled_basics)
      token_basics(
        myroot->type = at,
        myroot->filename = (const char*)token.file,
        myroot->linenum = token.linenum,
        myroot->pos = token.pos
      );
    if (!read_next)
      token = get_next_token();
    
    myroot = parse_binary_or_unary_post(ast, token, myroot, prec_min);
    return myroot;
  }
  
  AST_Node* AST_Builder::parse_binary_or_unary_post(AST* ast, token_t &token, AST_Node *left_node, int prec_min) {
    switch (token.type)
    {
      case TT_DECLARATOR: case TT_DECFLAG: case TT_CLASS: case TT_STRUCT: case TT_ENUM: case TT_UNION: case TT_EXTERN:
        return left_node;
      
      case TT_IDENTIFIER: case TT_DEFINITION:
        return left_node;
      
      case TT_TYPENAME:
        token.report_error(cparse->herr, "Unimplemented: typename.");
        delete left_node;
        return NULL;
      
      case TT_COLON:
        return left_node;
      
      case TT_GREATERTHAN:
        if (!ast->tt_greater_is_op)
          return left_node; 
        goto case_TT_OPERATOR;
        
      case TT_SCOPE: {
        track(string("::"));
        token = get_next_token();
        AST_Node *right = parse_expression(ast, token, precedence::scope + 1);
        if (!right) {
          token.report_error(cparse->herr, "Expected qualified-id for scope access");
          delete left_node;
          return NULL;
        }
        left_node = new AST_Node_Scope(left_node,right,"::");
        break;
      }
      case TT_MEMBEROF:
        track(string("::*"));
        token.report_error(cparse->herr, "Not handled: (class::*) pointers");
        delete left_node;
        return NULL;
        
      case TT_LESSTHAN:
        if (left_node->type == AT_SCOPE || left_node->type == AT_DEFINITION || left_node->type == AT_TEMPID)
        {
          if (precedence::scope < prec_min)
            return left_node;
          definition *def = left_node->coerce(error_context(cparse->herr, token)).def;
          if ((def && (def->flags & DEF_TEMPLATE)) || (left_node->type == AT_TEMPID)
          ||  (left_node->type == AT_SCOPE && ((AST_Node_Scope*)left_node)->right && ((AST_Node_Scope*)left_node)->right->type == AT_TEMPID))
          {
            track(string("<"));
            AST_Node_TempInst *ti = new AST_Node_TempInst(left_node, "()<>");
            token = get_next_token();
            
            bool gtio = ast->tt_greater_is_op;
            ast->tt_greater_is_op = false;
            bool closed = false;
            for (;;) {
              AST_Node *p = parse_expression(ast, token, precedence::comma + 1);
              
              if (p == NULL) {
                ast->tt_greater_is_op = gtio;
                delete ti;
                return NULL;
              }
              ti->params.push_back(p);
              if (token.type == TT_GREATERTHAN){
				  token = get_next_token(); 
				  closed = true; 
				  break; }
              if (token.type == TT_COMMA){
              token = get_next_token(); 
              continue; 
              }
              token.report_errorf(cparse->herr, "Expected closing triangle bracket before %s");
              break;
            }
            if (!closed) {
              ast->tt_greater_is_op = gtio;
              delete ti;
              return NULL;
            }            
            track(string(">"));
            ast->tt_greater_is_op = gtio;
            left_node = ti;
            break;
          }
        }
          // Continue to next case
          
      case TT_OPERATOR: case_TT_OPERATOR: {
          string op(token.content.toString());
          map<string,symbol>::iterator b = symbols.find(op);
          if (b == symbols.end()) {
            token.report_error(cparse->herr, "Operator `" + token.content.toString() + "' not defined");
            delete left_node;
            return NULL;
          }
          if (left_node->type == AT_DEFINITION) {
            AST_Node_Definition *ad = (AST_Node_Definition*)left_node;
            if (!ad->def) {
              token.report_error(cparse->herr, "Invalid definition in expression");
              delete left_node;
              return NULL;
            }            
            if (ad->def->flags & DEF_TYPENAME) {
              full_type cme(ad->def);
              left_node = new AST_Node_Type(cme);
              delete ad;
            }
          }
          if (left_node->type == AT_TYPE) {
            if (token.content.len == 1) {
              if (*token.content.str == '*') {
                ((AST_Node_Type*)left_node)->dec_type.refs.push(ref_stack::RT_POINTERTO);
                token = get_next_token();
                break;
              }
              if (*token.content.str == '&') {
                ((AST_Node_Type*)left_node)->dec_type.refs.push(ref_stack::RT_REFERENCE);
                token = get_next_token();
                break;
              }
            }
            token.report_error(cparse->herr, "Cannot operate on type `" + ((AST_Node_Type*)left_node)->dec_type.toString() + "'");
            delete left_node;
            return NULL;
          }
          symbol &s = b->second;
          if (s.type & ST_BINARY) {
            if (s.prec_binary < prec_min)
              return left_node;
            token = get_next_token();
            track(op);
            AST_Node *right = parse_expression(ast, token, s.prec_binary + !(s.type & ST_RTL_PARSED));
            if (!right) {
              token.report_error(cparse->herr, "Expected secondary expression after binary operator " + op);
              delete left_node;
              return NULL;
            }
            left_node = new AST_Node_Binary(left_node,right,op);
            break;
          }
          if (s.type & ST_TERNARY) {
            if (s.prec_binary < prec_min)
              return left_node;
            string ct(token.content.toString());
            track(ct);
            
            token = get_next_token();
            AST_Node* exptrue = parse_expression(ast, token, 0);
            if (!exptrue) {
              delete left_node;
              return NULL;
            }
            if (token.type != TT_COLON) {
              token.report_error(cparse->herr, "Colon expected to separate ternary operands");
              delete left_node;
              delete exptrue;
              return NULL;
            }
            track(string(":"));
            
            token = get_next_token();
            AST_Node* expfalse = parse_expression(ast, token, 0);
            if (!expfalse) {
              delete left_node;
              delete exptrue;
              return NULL;
            }
            
            left_node = new AST_Node_Ternary(left_node,exptrue,expfalse,ct);
            break;
          }
          if (s.type & ST_UNARY_POST) {
            if (s.prec_unary_post < prec_min)
              return left_node;
            left_node = new AST_Node_Unary(left_node, op, false); 
            token = get_next_token();
          }
        }
        break;
      case TT_TILDE:
      
      case TT_LEFTPARENTH:
          if (left_node->type == AT_DEFINITION or left_node->type == AT_TYPE or left_node->type == AT_SCOPE) {
            full_type ltype = left_node->coerce(error_context(cparse->herr, token));
            if (ltype.def and ltype.def->flags & DEF_TYPENAME)
            {
              AST_Node_Type *ant;
              full_type ft_stacked, *ft_annoying;
              if (left_node->type == AT_TYPE)
                ft_annoying = &(ant = (AST_Node_Type*)left_node)->dec_type;
              else
                ant = NULL, ft_annoying = &ft_stacked;
              full_type &ft = *ft_annoying;
              
              lex_buffer lb(cparse->lex);
              bool is_cast = true; // True if the contents of these parentheses are part of the cast;
              // For example, in bool(*)(), the (*) is part of the cast. In bool(10), (10) is not part of the cast.
              
              lb.push(token);
              for (int depth = 1;;) {
                token_t &tk = lb.push(get_next_token());
                if (tk.type == TT_RIGHTPARENTH) {
                    if (!--depth) { token = tk; break; }
                }
                else if (tk.type == TT_LEFTPARENTH)
                  ++depth;
                else if (tk.type == TT_ENDOFCODE)
                  break;
                else if (tk.type != TT_OPERATOR or tk.content.len != 1
                     or (*tk.content.str != '*' and *tk.content.str != '&'))
                  is_cast = false;
              }
              if (token.type != TT_RIGHTPARENTH) {
                token.report_errorf(cparse->herr, "Expected closing parenthesis to cast here before %s");
                delete left_node;
                return NULL;
              }
              
              lb.reset();
              cparse->lex = &lb;
                token = get_next_token();
                if (is_cast) {
                  cparse->read_referencers(ft.refs, ft, token, search_scope); // Read all referencers
                  track(ft.refs.toString());
                  if (!ant) {
                    delete left_node;
                    left_node = ant = new AST_Node_Type(ft);
                    token_basics(void(),
                      left_node->filename = (const char*)token.file,
                      left_node->linenum = token.linenum,
                      left_node->pos = token.pos
                    );
                  }
                }
                else {
                  #if defined(DEBUG_MODE) && DEBUG_MODE
                    if (token.type != TT_LEFTPARENTH)
                      token.report_errorf(cparse->herr, "INTERNAL ERROR: %s is not a left parenthesis. This should not happen.");
                  #endif
                  track(string("("));
                  token = get_next_token();
                  AST_Node* operand = parse_expression(ast, token, 0);
                  if (!operand) {
                    token.report_error(cparse->herr,
                        "Expected expression inside cast");
                    delete left_node;
                    return NULL;
                  }
                  if (token.type != TT_RIGHTPARENTH) {
                    token.report_errorf(cparse->herr, "Expected closing parenthesis before %s");
                    delete operand;
                    delete left_node;
                    cparse->lex = lb.fallback_lexer;
                    return NULL;
                  }
                  token = get_next_token();
                  AST_Node_Cast* nr = new AST_Node_Cast(operand, ft);
                  nr->content = nr->cast_type.toString();
                  delete left_node;
                  left_node = nr;
                  token_basics(
                    void(),
                    left_node->filename = (const char*)token.file,
                    left_node->linenum = token.linenum,
                    left_node->pos = token.pos
                  );
                  track(string(")"));
                }
              cparse->lex = lb.fallback_lexer;
              break;
            }
            track(string("("));
            token = get_next_token();
            
            bool gtio = ast->tt_greater_is_op; ast->tt_greater_is_op = true;
            AST_Node *params = parse_expression(ast, token, precedence::all);
            ast->tt_greater_is_op = gtio;
            if (!params) {
              token.report_error(cparse->herr, "Expected secondary expression after binary operator");
              delete left_node;
              return NULL;
            }
            if (token.type != TT_RIGHTPARENTH) {
              token.report_errorf(cparse->herr, "Expected closing parenthesis here before %s");
              FATAL_RETURN(left_node);
            }
            left_node = new AST_Node_Binary(left_node,params,"");
            token = get_next_token(); // Skip that closing paren
            track(string(")"));
            break;
          }
        return left_node;
      
      case TT_COMMA: {
          if (precedence::comma < prec_min)
            return left_node;
          token = get_next_token();
          string op(","); track(op);
          AST_Node *right = parse_expression(ast, token, precedence::comma);
          if (!right) {
            token.report_error(cparse->herr, "Expected secondary expression after comma");
            delete left_node;
            return NULL;
          }
          left_node = new AST_Node_Binary(left_node,right,op);
        } break;
      
      case TT_LEFTBRACKET: {
          if (precedence::unary_post < prec_min)
            return left_node;
          token = get_next_token();
          string op("["); track(op);
          AST_Node *indx = parse_expression(ast, token, precedence::comma);
          if (!indx) {
            token.report_error(cparse->herr, "Expected index for array subscript");
            delete left_node;
            return NULL;
          }
          left_node = new AST_Node_Subscript(left_node, indx);
          if (token.type != TT_RIGHTBRACKET) {
            token.report_errorf(cparse->herr, "Expected closing bracket to array subscript before %s");
            return left_node;
          } track(string("]"));
          token = get_next_token();
        } break;
      
      case TT_LEFTBRACE:
      case TT_SEMICOLON:
      case TT_STRINGLITERAL:
      case TT_CHARLITERAL:
      case TT_DECLITERAL:
      case TT_HEXLITERAL:
      case TT_OCTLITERAL:
      
      case TT_ELLIPSIS:
      
      case TT_RIGHTPARENTH: case TT_RIGHTBRACKET: case TT_RIGHTBRACE: return left_node;
      
      case TT_TEMPLATE: case TT_NAMESPACE: case TT_ENDOFCODE: case TT_TYPEDEF:
      case TT_USING: case TT_PUBLIC: case TT_PRIVATE: case TT_PROTECTED: case TT_FRIEND:
      case TT_ALIGNAS: case TT_AUTO: case TT_CONSTEXPR: case TT_STATIC_ASSERT:
      
      case TT_ASM: case TT_OPERATORKW: case TT_SIZEOF: case TT_ISEMPTY: case TT_ALIGNOF: case TT_DECLTYPE: case TT_TYPEID:
      case TT_CONST_CAST: case TT_STATIC_CAST: case TT_DYNAMIC_CAST: case TT_REINTERPRET_CAST:
      case TT_NEW: case TT_DELETE:
      case TT_NOEXCEPT:
      #include <User/token_cases.h>
      return left_node;
      
      case TTM_CONCAT: case TTM_TOSTRING: case TT_INVALID: default: return left_node;
    }
    return parse_binary_or_unary_post(ast, token, left_node, prec_min);
  }
  
  token_t AST_Builder::get_next_token() {
    return search_scope? cparse->lex->get_token_in_scope(search_scope,cparse->herr) : cparse->lex->get_token(cparse->herr);
  }
  
  
  //===========================================================================================================================
  //=: Public API :============================================================================================================
  //===========================================================================================================================
  
  int AST_Builder::parse_expression(AST *ast, int prec) {
    token_t token = get_next_token();
    if ((ast->root = parse_expression(ast, token, prec)))
      return 0;
    return 1;
  }
  
  int AST_Builder::parse_expression(AST *ast, token_t &token, definition_scope *scope, int precedence) {
    search_scope = scope;
    return !(ast->root = parse_expression(ast, token, precedence));
  }


  //===========================================================================================================================
  //=: Evaluators :============================================================================================================
  //===========================================================================================================================

namespace jdi {
  value AST::eval(const error_context &errc) const {
    if (!root) {
      errc.report_error("Evaluating a broken expression");
      return value();
    }
    return root->eval(errc);
  }
}

namespace jdip {
	
static bool parse_integer_literal(
    const string& text,
    int base,
    long& result)
{
    if (text.empty() ||
        text[0] < '0' ||
        text[0] > '9') {
        return false;
    }

    errno = 0;
    char* end = NULL;

    const long parsed = strtol(text.c_str(), &end, base);

    if (errno == ERANGE || end == text.c_str() || *end != '\0')
        return false;

    result = parsed;
    return true;
}	
  value AST_Node::eval(const error_context &errc) const {
    if (type == AT_DECLITERAL) {
      dec_literal:
      if (content.empty()) {
        errc.report_error("Cannot evaluate an empty numeric literal");
        return value();
      }
      
      string number = content;
      size_t suffix_pos = number.size();

      while (suffix_pos > 0) {
        const char ch = number[suffix_pos - 1];
        if (ch != 'f' && ch != 'F' &&
            ch != 'd' && ch != 'D' &&
            ch != 'l' && ch != 'L' &&
            ch != 'u' && ch != 'U')
          break;
        --suffix_pos;
      }

      const string suffix = number.substr(suffix_pos);
      number.resize(suffix_pos);

      if (number.empty()) {
        errc.report_error("Invalid numeric literal");
        return value();
      }

      const bool is_float =
          number.find('.') != string::npos ||
          number.find('e') != string::npos ||
          number.find('E') != string::npos ||
          suffix.find_first_of("fFdD") != string::npos;

      if (is_float) {
        if (suffix.size() > 1 ||
            suffix.find_first_not_of("fFdDlL") != string::npos) {
          errc.report_error("Invalid floating-point literal suffix");
          return value();
        }

        errno = 0;
        char* end = NULL;
        const double parsed = strtod(number.c_str(), &end);

        if (errno == ERANGE ||
            end == number.c_str() ||
            *end != '\0') {
          errc.report_error("Invalid or out-of-range floating-point literal");
          return value();
        }
        
        if (suffix == "f" || suffix == "F")
          return value(static_cast<double>(
              static_cast<float>(parsed)));

        return value(parsed);
      }
        if (suffix.find_first_of("uU") != string::npos) {
        errc.report_error(
            "Unsigned integer literals are not supported by JDI value storage");
        return value();
      }

      if (suffix != "" &&
          suffix != "l" &&
          suffix != "L" &&
          suffix != "ll" &&
          suffix != "LL") {
        errc.report_error("Invalid integer literal suffix");
        return value();
      }

      long parsed = 0;
      if (!parse_integer_literal(number, 10, parsed)) {
        errc.report_error("Invalid or out-of-range decimal integer literal");
        return value();
      }

      return value(parsed);
    }
    if (type == AT_OCTLITERAL) {
      if (content.length() == 1)
        return value(static_cast<long>(content[0] - '0'));
      long parsed = 0;
      if (!parse_integer_literal(content, 8, parsed)) {
        errc.report_error("Invalid or out-of-range octal integer literal");
        return value();
      }
      return value(parsed);
    }
    if (type == AT_HEXLITERAL) {
      long parsed = 0;
      if (!parse_integer_literal(content, 16, parsed)) {
        errc.report_error("Invalid or out-of-range hexadecimal integer literal");
        return value();
      }
      return value(parsed);
    }
    if (type == AT_STRLITERAL)
      return value(content);
    if (type == AT_CHRLITERAL)
      return value(parselong(content));
    errc.report_error("Evaluating unknown node type");
    return value();
  }
  value AST_Node_Definition::eval(const error_context &errc) const {
    if (def) {
      if (def->flags & DEF_VALUED)
        return ((definition_valued*)def)->value_of;
      if (def->flags & DEF_TEMPPARAM)
        return value(VT_DEPENDENT);
    }
    errc.report_error("Evaluating null definition");
    return value();
  }
  value AST_Node_Ternary::eval(const error_context &errc) const {
    if (!exp) {
      errc.report_error("Bad ternary expression: cannot be evaluated");
      return value();
    }
    value e = exp->eval(errc);
    if (e.type == VT_NONE || e.type == VT_DEPENDENT)
      return e;
    return value_boolean(e)?
      (left?left->eval(errc):   (errc.report_error("Bad ternary left operand: cannot be evaluated"), value())):
      (right?right->eval(errc): (errc.report_error("Bad ternary right operand: cannot be evaluated"), value()));
  }
  value AST_Node_Binary::eval(const error_context &errc) const {
    if (!left or !right) {
      errc.report_error("Invalid (null) operands");
      return value();
    }
    symbol_iter si = symbols.find(content);
    if (si == symbols.end()) {
      errc.report_error("Internal error! Operator not found!");
      return value();
    }
    symbol &s = si->second;
    if (!s.operate) {
      errc.report_error("Internal error: Operator has no definition");
      return value();
    }

    const value l = left->eval(errc);
    if (l.type == VT_NONE || l.type == VT_DEPENDENT)
      return l;

    const value r = right->eval(errc);
    if (r.type == VT_NONE || r.type == VT_DEPENDENT)
      return r;

    return s.operate(l, r);
  }
  value AST_Node_Scope::eval(const error_context &errc) const {
    if (!left || !right) {
      errc.report_error("Invalid scope expression: missing operand");
      return value();
    }
	  
    full_type res = left->coerce(errc);
    if (res.def == arg_key::abstract)
      return value(VT_DEPENDENT);
    if (!res.def or !(res.def->flags & DEF_SCOPE)) {
      errc.report_error("Invalid scope " + (res.def? "`" + res.def->name + "'" : "(NULL)"));
      return value();
    }
    
    definition* d = ((definition_scope*)res.def)->find_local(right->content);
    if (!d or not(d->flags & DEF_VALUED)) {
      if (res.def->flags & DEF_DEPENDENT)
        return value(VT_DEPENDENT);
      errc.report_error("AST evaluation failure: No `" + right->content + "' found in " + res.def->kind() + " `" + res.def->name + "'");
      return value();
    }
    return ((definition_valued*)d)->value_of;
  }
  value AST_Node_Unary::eval(const error_context &errc) const {
    if (!operand) {
      errc.report_error("No operand to unary (operator" + content + ")!");
      return value();
    }
    symbol_iter si = symbols.find(content);
    if (si == symbols.end()) {
      errc.report_error("Unknown unary operator: " + content);
      return value();
    }    
    if (prefix) {
      if (!si->second.operate_unary_pre) {
        errc.report_error("No method to unary (operator" + content + ")!");
        return value();
      }
      const value b4 = operand->eval(errc);
      if (b4.type == VT_NONE || b4.type == VT_DEPENDENT)
        return b4;
      return si->second.operate_unary_pre(b4);
    }
    else {
      if (!si->second.operate_unary_post) {
        errc.report_error("No method to unary (operator" + content + ")!");
        return value();
      }
      const value b4 = operand->eval(errc);
      if (b4.type == VT_NONE || b4.type == VT_DEPENDENT)
        return b4;
      return si->second.operate_unary_post(b4);
    }
  }
  /*value AST_Node_Group::eval() {
    return root?root->eval(errc):value();
  }*/
  value AST_Node_Parameters::eval(const error_context &errc) const {
    errc.report_error("Evaluating a function call is not supported.");
    return value(); // We can't evaluate a function call ;_;
  }
  value AST_Node_Type::eval(const error_context &errc) const {
    errc.report_error("Evaluating a type for value");
    return value();
  }
  value AST_Node_sizeof::eval(const error_context &errc) const {
    if (!operand) {
      errc.report_error("Computing size of invalid type");
      return value();
    }
    definition* cd = operand->coerce(errc).def;

    if (cd == arg_key::abstract)
     return value(VT_DEPENDENT);

    if (!cd) {
    errc.report_error("Cannot determine size of expression");
     return value();
    }
    const size_t size = cd->size_of(errc);

    if (static_cast<uintmax_t>(size) >
        static_cast<uintmax_t>(LONG_MAX)) {
        errc.report_error("Type size exceeds supported integer range");
        return value();
    }
    
    return value(static_cast<long>(size));
}
  value AST_Node_Cast::eval(const error_context &errc) const {
    if (!operand || !cast_type.def) {
      errc.report_error("Invalid cast type");
      return value();
    }

    const value source = operand->eval(errc);
    if (source.type == VT_NONE || source.type == VT_DEPENDENT)
      return source;
   
    if (cast_type.def == builtin_type__int)
      if (cast_type.flags & builtin_flag__long)
        if (cast_type.flags & builtin_flag__unsigned)
          return value((long)source);
        else
          return value((long)(int)source);
      else if (cast_type.flags & builtin_flag__short)
        if (cast_type.flags & builtin_flag__unsigned)
          return value(static_cast<long>(
              static_cast<unsigned short>(static_cast<long>(source))));
        else
          return value((long)(short)(long)source);
      else
        if (cast_type.flags & builtin_flag__unsigned)
          return value((long)(unsigned int)(long)source);
        else
          return value((long)(int)(long)source);
    else if (cast_type.def == builtin_type__float)
      return value((double)(float)(double)source);
    else if (cast_type.def == builtin_type__double)
      return value((double)source);
    else if (cast_type.def == builtin_type__char)
      return value((long)(char)(long)source);
    else if (cast_type.def == builtin_type__bool)
      return value((long)(bool)source);
    errc.report_error("Attempt to cast to `" + cast_type.def->name + "'");
    return value();
  }
  value AST_Node_Array::eval(const error_context &errc) const {
    if (elements.empty())
      return value(0l);

    if (!elements.front()) {
      errc.report_error("Invalid array expression: null element");
      return value();
    }

    return elements.front()->eval(errc);
  }
  value AST_Node_new::eval(const error_context &errc) const {
    if (!position) {
      errc.report_error("Cannot perform allocation in AST evaluation: not safe");
      return value();
    }
    return position->eval(errc);
  }
  value AST_Node_delete::eval(const error_context &errc) const {
    errc.report_error("Cannot delete pointers in AST evaluation: unsafe");
    return value();
  }
  value AST_Node_Subscript::eval(const error_context &errc) const
  {
   if (!left || !index) {
   errc.report_error("Invalid array subscript: missing operand");
   return value();
   }
	  
    value iv = index->eval(errc);
    if (iv.type == VT_NONE)
      return iv;

    if (iv.type == VT_DEPENDENT)
      return iv;

    if (iv.type != VT_INTEGER) {
      errc.report_error("Array index must be an integer");
      return value();
   }   
    const long signed_index = (long)iv;
    if (signed_index < 0) {
      errc.report_error("Negative array index");
      return value();
    }
    const size_t ivl = static_cast<size_t>(signed_index);
      
    if (left->type == AT_ARRAY)
    {
      AST_Node_Array* la = (AST_Node_Array*)left;
      if (ivl >= la->elements.size()) {
        errc.report_error("Out of bounds read: accessing element " +
                          std::to_string(ivl) + " of array of size " +
                          std::to_string(la->elements.size()));
        return value();
      }
      AST_Node* element = la->elements[ivl];
      if (!element) {
        errc.report_error("Invalid array expression: null element");
        return value();
      }
      return element->eval(errc);
    }
    else
    {
      value av = left->eval(errc);
      if (av.type == VT_NONE)
        return av;
      if (av.type == VT_DEPENDENT)
        return av;       
      if (av.type != VT_STRING) {
        errc.report_error("Subscripted expression is not an array or string");
        return value();
	}
      const string str = static_cast<string>(av);
      if (ivl >= str.size())
        return value(0L);
      return value(static_cast<long>(
          static_cast<unsigned char>(str[ivl])));
    }
  }
  value AST_Node_TempInst::eval(const error_context &errc) const {
    errc.report_error("Attempting to evaluate a template instantiation.");
    return value(); // Evaluating a template instantiatoin, eg, basic_string<char>. Derp. Shouldn't happen in parser code.
  }
  value AST_Node_TempKeyInst::eval(const error_context &errc) const {
    errc.report_error("Attempting to evaluate a template instantiation.");
    return value(); // Evaluating a template instantiatoin, eg, basic_string<char>. Derp. Shouldn't happen in parser code.
  }
  
  //===========================================================================================================================
  //=: Coercers :==============================================================================================================
  //===========================================================================================================================
  
}

namespace jdi {
  full_type AST::coerce(const error_context &errc) const {
    return root? root->coerce(errc) : full_type();
  }
}

namespace jdip {
full_type AST_Node::coerce(const error_context &) const {
    full_type res;
    res.def = builtin_type__int;
    res.flags = 0;

    if (type != AT_DECLITERAL)
        return res;

    const size_t length = content.length();
    const bool is_floating =
        content.find_first_of(".eE") != string::npos;

    if (is_floating) {
        res.def = builtin_type__double;

        for (size_t i = length; i > 0 && is_letter(content[i - 1]); --i) {
            if (content[i - 1] == 'f' || content[i - 1] == 'F') {
                res.def = builtin_type__float;
                break;
            }
        }
    } else {
        // Integer suffixes.
        for (size_t i = length;
             i > 0 && is_letter(content[i - 1]); --i) {
            const char suffix = content[i - 1];

            if (suffix == 'l' || suffix == 'L')
                res.flags |= builtin_flag__long;
            else if (suffix == 'u' || suffix == 'U')
                res.flags |= builtin_flag__unsigned;
        }        
    }
    return res;

}
  
  full_type AST_Node_Binary::coerce(const error_context &errc) const {
    //TODO: Implement using operator() functions.
    if (!left || !right) {
      errc.report_error("Invalid binary expression: missing operand");
      return full_type();
    }    

    full_type left_type = left->coerce(errc);

    if (left_type.def == arg_key::abstract)
      return left_type;

    if (!left_type.def)
      return full_type();

    full_type right_type = right->coerce(errc);

    if (right_type.def == arg_key::abstract)
      return right_type;

    if (!right_type.def)
      return full_type();

    return left_type;
  }
  
  full_type AST_Node_Scope::coerce(const error_context &errc) const {
    if (!left || !right) { 
      errc.report_error("Invalid operands to scope resolution"); 
      return full_type(); 
    } 
 	  
    full_type res = left->coerce(errc);
    if (!res.def)
      return errc.report_error("Scope to access is NULL!"), full_type();
    if (res.def == arg_key::abstract)
      return res.def;
    if (!(res.def->flags & DEF_SCOPE)) {
      res.reduce();
      if (!res.def)
        return errc.report_error("Scope is typedef to NULL!"), full_type();
      if (!(res.def->flags & DEF_SCOPE))
        return errc.report_error("Bad scope `" + res.def->name + "' (" + flagnames(res.def->flags) + ")"), full_type();
    }
    if (res.def == arg_key::abstract)
      return arg_key::abstract;
    definition_scope *scp = (definition_scope*)res.def;
    res.def = scp->find_local(right->content);
    if (!res.def) {
      if (scp->flags & DEF_DEPENDENT)
        return arg_key::abstract;
      errc.report_error("Scope `" + scp->name + "' (`" + left->toString() + "') has no member `" + right->content + "'");
      return full_type();
    }
    return res;
  }
  
  full_type AST_Node_Cast::coerce(const error_context &errc) const {
    if (!operand || !cast_type.def) {
      errc.report_error("Invalid cast expression");
      return full_type();
    }
    return cast_type;
  }
  
  full_type AST_Node_Definition::coerce(const error_context &errc) const {
    full_type res;
    if (!def) {
      errc.report_error("Cannot determine type of null definition");
      return full_type();
    }
    
    if (def->flags & DEF_TYPED) {
      res.def = ((definition_typed*)def)->type;
      res.refs.copy(((definition_typed*)def)->referencers);
      res.flags = ((definition_typed*)def)->modifiers;
    }
    else
      res.def = def;
    return res;
  }
  
  full_type AST_Node_Parameters::coerce(const error_context &errc) const {
    #ifdef DEBUG_MODE
      if (!func || func->type != AT_DEFINITION or !((AST_Node_Definition*)func)->def or !(((AST_Node_Definition*)func)->def->flags & DEF_FUNCTION)) {
        errc.report_error("Left-hand of parameter list not a function");
        return full_type();
      }
    #endif
    vector<full_type> param_types;
    param_types.reserve(params.size());
    for (vector<AST_Node*>::const_iterator it = params.begin(); it != params.end(); ++it) {
      if (!*it) {
        errc.report_error("Invalid function call: null argument");
        return full_type();
      }

      full_type param_type = (*it)->coerce(errc);

      if (param_type.def == arg_key::abstract)
        return arg_key::abstract;

      if (!param_type.def)
        return full_type();

      param_types.push_back(param_type);
  }
    //definition_function* df = (definition_function*)((AST_Node_Definition*)func)->def;
    // TODO: Overload resolution
    // FIXME: Overload resolution!
    full_type res;
    res.def = builtin_type__int;
    //res.refs.copy(df->referencers);
    //res.refs.pop();
    //res.flags = df->flags;
    return res;
  }
  
  full_type AST_Node_sizeof::coerce(const error_context &) const {
    full_type res;
    res.def = builtin_type__long;
    res.flags = builtin_flag__unsigned;
    return res;
  }
  
  full_type AST_Node_Ternary::coerce(const error_context &errc) const {
    if (!exp || !left || !right) {
      errc.report_error("Invalid ternary expression: missing operand");
      return full_type();
    }
	  
    full_type t1 = left->coerce(errc), t2 = right->coerce(errc);

    if (!t1.def || !t2.def) {
      errc.report_error("Cannot determine ternary operand types");
      return full_type();
    }
    
    // FIXME: introduce common type resolution here using whatever casts_to() is used in overload resolution
    if (t1 != t2) {
      errc.report_error("ERROR: Operands to ternary operator differ in type.");
      return full_type();
    }      
    return t1;
  }
  
  full_type AST_Node_Type::coerce(const error_context &) const {
    full_type ret;
    ret.copy(dec_type);
    return ret;
  }
  
  full_type AST_Node_Unary::coerce(const error_context &errc) const {
    if (!operand) {
      errc.report_error("Invalid unary expression: missing operand");
      return full_type();
    }

    if (content.empty()) {
      errc.report_error("Invalid unary expression: missing operator");
      return full_type();
    }
	  
    switch (content[0]) {
      case '+':
      case '-':
      case '~': {
        full_type operand_type = operand->coerce(errc);

        if (operand_type.def == arg_key::abstract)
          return operand_type;

        if (!operand_type.def)
          return full_type();

        return operand_type;
      }
      case '*': {
        full_type res = operand->coerce(errc);
        if (res.def == arg_key::abstract)
          return res;       
        if (!res.def || !res.refs.size()) {
          errc.report_error("Invalid unary dereference: operand is not a pointer");
          return full_type();
        }
        res.refs.pop();
        return res;
      }
      case '&': {
        full_type res = operand->coerce(errc);
        if (res.def == arg_key::abstract)
          return res;        
        if (!res.def)
          return full_type();
        res.refs.push(ref_stack::RT_POINTERTO);
        return res;
      }
      case '!': return builtin_type__bool;
      default:
        errc.report_error("ERROR: Unknown coercion pattern for unary operator `" + content + "'");
         return full_type();
    }
  }
  
  full_type AST_Node_Array::coerce(const error_context &errc) const {
    if (elements.size()) {
      for (const AST_Node* element : elements) {
        if (!element) {
          errc.report_error("Invalid array expression: null element");
          return full_type();
        }
      }
		
      full_type res = elements[0]->coerce(errc);
      if (!res.def) {
        return full_type();
      }
      
      res.refs.push_array(elements.size());
      return res;
    }
    full_type res(builtin_type__int);
    res.refs.push_array(0);
    return res;
  }
  
  full_type AST_Node_new::coerce(const error_context &errc) const {
    full_type res = alloc_type;

    if (bound) {
      const value bound_value = bound->eval(errc);
      
      if (bound_value.type == VT_DEPENDENT)
        return arg_key::abstract;

      if (bound_value.type == VT_NONE)
        return full_type();

      if (bound_value.type != VT_INTEGER) {
        errc.report_error("Array allocation bound must be an integer");
        return full_type();
      }

      const long bound_size = static_cast<long>(bound_value);
      if (bound_size < 0) {
        errc.report_error("Array allocation bound cannot be negative");
        return full_type();
      }

      res.refs.push_array(bound_size);
    } else {
      res.refs.push_array(0);
    }

    return res;
  }
  
  full_type AST_Node_delete::coerce(const error_context &errc) const {
    errc.report_warning("Type of delete expression not ignored");
    return builtin_type__void;
  }
  
  full_type AST_Node_Subscript::coerce(const error_context &errc) const {
    if (!left || !index) {
      errc.report_error("Invalid operands to []");
      return full_type();
    }
    full_type res = left->coerce(errc);
    if (res.def == arg_key::abstract)
      return res;
    if (!res.def)
      return full_type();          
    if (!res.refs.size()) {
      // FIXME: Look up operator[] here; check for return type
      if (index->type != AT_ARRAY) {
        errc.report_error("Left operand of array indices is not an array");
        return full_type();
      }
      res = index->coerce(errc);
    }

    if (!res.refs.size()) {
      errc.report_error("Cannot determine element type for subscript expression");
      return full_type();
    }
   
    res.refs.pop(); // Dereference that bitch
    return res;
  }
  
  full_type AST_Node_TempInst::coerce(const error_context &errc) const
  {
    if (!temp) {
      errc.report_error("Invalid template instantiation: missing template");
      return full_type();
    }
	  
    full_type tpd = temp->coerce(errc);
    
    if (tpd.def == arg_key::abstract)
      return arg_key::abstract;
    if (!tpd.def or not(tpd.def->flags & DEF_TEMPLATE)) {
      errc.report_error("Bad template type " + (tpd.def? tpd.def->name : "(NULL)"));
      return full_type();
    }
    
    definition_template *tplate = (definition_template*)tpd.def;
    arg_key k(tplate->params.size());
    k.mirror_types(tplate);
    if (tplate->params.size() < params.size()) {
      errc.report_error("Too many parameters to template instantiation; `"
                        + temp->toString() + "' accepts " + value(long(tplate->params.size())).toString()
                        + " parameters, but " + value(long(params.size())).toString() + " were given");
      return full_type();
    }
    
    for (size_t i = 0; i < params.size(); ++i) {
      if (!params[i]) {
        errc.report_error("Invalid template argument");
        return full_type();
      }
		
      definition* template_param = tplate->params[i];
      if (!template_param) {
        errc.report_error("Invalid template definition: null parameter");
        return full_type();
      }

      if (template_param->flags & DEF_TYPENAME) {
        full_type t = params[i]->coerce(errc);
        if (!t.def)
          return full_type();
        if (t.def == arg_key::abstract || t.def->flags & DEF_DEPENDENT)
          return arg_key::abstract;
        k.put_type(i, t);
      }
      else {
        value v = params[i]->eval(errc);
        if (v.type == VT_DEPENDENT) // Bail out returning void if we have dependent parameters
          return arg_key::abstract;
        if (v.type == VT_NONE) {
          errc.report_error("Invalid value in template argument");
          return full_type();
        }         
        k.put_value(i, v);
      }
    }
    check_read_template_parameters(k, params.size(), tplate, errc.get_token(), errc.get_herr());
    return full_type(tplate->instantiate(k, errc));
  }
  full_type AST_Node_TempKeyInst::coerce(const error_context &errc) const {
    if (key.is_abstract())
      return arg_key::abstract;
    if (!temp) {
      errc.report_error("Invalid template instantiation: null template");
      return full_type();
    }      
    return full_type(temp->instantiate(key, errc));
  }
  
  //===========================================================================================================================
  //=: Constructors :==========================================================================================================
  //===========================================================================================================================
  
  static string str_sizeof("sizeof",6);
  static string str_cast("cast",4);
  
  AST_Node::AST_Node(AST_TYPE tp): type(tp) {}
  AST_Node::AST_Node(string ct, AST_TYPE tp): type(tp), content(ct) {}
  AST_Node_Definition::AST_Node_Definition(definition* d, string ct): AST_Node(ct, AT_DEFINITION), def(d) {}
  AST_Node_Scope::AST_Node_Scope(AST_Node* l, AST_Node* r, string op): AST_Node_Binary(l,r,op, AT_SCOPE) {}
  AST_Node_Type::AST_Node_Type(full_type &ft): AST_Node(AT_TYPE) { dec_type.swap(ft); }
  AST_Node_Unary::AST_Node_Unary(AST_TYPE tp, AST_Node* r): AST_Node(tp), operand(r) {}
  AST_Node_Unary::AST_Node_Unary(AST_Node* r, string ct, bool pre, AST_TYPE tp): AST_Node(ct, tp), operand(r), prefix(pre) {}
  AST_Node_Unary::AST_Node_Unary(AST_Node* r, string ct, bool pre): AST_Node(ct, pre? AT_UNARY_PREFIX : AT_UNARY_POSTFIX), operand(r), prefix(pre) {}
  AST_Node_sizeof::AST_Node_sizeof(AST_Node* param, bool n): AST_Node_Unary(param, str_sizeof, AT_SIZEOF), negate(n) {}
  AST_Node_Cast::AST_Node_Cast(AST_Node* param, const full_type& ft, cast_modes cmode): AST_Node_Unary(param, str_cast, AT_CAST), cast_mode(cmode) { cast_type.copy(ft); }
  AST_Node_Cast::AST_Node_Cast(AST_Node* param, full_type& ft, cast_modes cmode): AST_Node_Unary(param, str_cast, AT_CAST), cast_mode(cmode) { cast_type.swap(ft); }
  AST_Node_Cast::AST_Node_Cast(AST_Node* param): AST_Node_Unary(param, str_cast, AT_CAST) {}
  AST_Node_Binary::AST_Node_Binary(AST_TYPE tp, AST_Node* l, AST_Node* r): AST_Node(tp), left(l), right(r) { type = AT_BINARYOP; }
  AST_Node_Binary::AST_Node_Binary(AST_Node* l, AST_Node* r, string op, AST_TYPE tp): AST_Node(op, tp), left(l), right(r) { type = tp; }
  AST_Node_Ternary::AST_Node_Ternary(AST_Node *expression, AST_Node *exp_true, AST_Node *exp_false): AST_Node(AT_TERNARYOP), exp(expression), left(exp_true), right(exp_false) { type = AT_TERNARYOP; }
  AST_Node_Ternary::AST_Node_Ternary(AST_Node *expression, AST_Node *exp_true, AST_Node *exp_false, string ct): AST_Node(ct, AT_TERNARYOP), exp(expression), left(exp_true), right(exp_false) { type = AT_TERNARYOP; }
  AST_Node_Parameters::AST_Node_Parameters(): AST_Node(AT_PARAMLIST), func(NULL) {}
  AST_Node_new::AST_Node_new(const full_type &t, AST_Node *p, AST_Node *b): AST_Node(AT_NEW), alloc_type(t), position(p), bound(b) {}
  AST_Node_new::AST_Node_new(): AST_Node(AT_NEW), alloc_type(), position(NULL), bound(NULL) {}
  AST_Node_new::~AST_Node_new() {
    delete position;
    delete bound;
  }

  AST_Node* AST_Node_new::duplicate() const {
    return new AST_Node_new(
      alloc_type,
      position ? position->duplicate() : NULL,
      bound ? bound->duplicate() : NULL
    );
  }    
  AST_Node_delete::AST_Node_delete(AST_Node* param, bool arr): AST_Node_Unary(param, arr? "delete" : "delete[]", AT_DELETE), array(arr) {}
  AST_Node_Subscript::AST_Node_Subscript(AST_Node* l, AST_Node *ind): AST_Node(AT_SUBSCRIPT), left(l), index(ind) {}
  AST_Node_Subscript::AST_Node_Subscript(): AST_Node(AT_SUBSCRIPT), left(NULL), index(NULL) {}
  AST_Node_TempInst::AST_Node_TempInst(definition_template* d):
      AST_Node(d ? d->name : string(), AT_INSTANTIATE),
      temp(d ? new AST_Node_Definition(d, d->name) : NULL) {}
  AST_Node_TempInst::AST_Node_TempInst(AST_Node* d, string c): AST_Node(c, AT_INSTANTIATE), temp(d) {}
  AST_Node_TempKeyInst::AST_Node_TempKeyInst(definition_template* t, const arg_key &k):
      AST_Node(t ? t->name : string(), AT_INSTBYKEY),
      temp(t),
      key(k) {}
  AST_Node_Array::AST_Node_Array(): AST_Node(AT_ARRAY) {}
  
  
  //===========================================================================================================================
  //=: Destructors :===========================================================================================================
  //===========================================================================================================================
  
  AST_Node::~AST_Node() { }
  AST_Node_Binary::~AST_Node_Binary() { delete left; delete right; }
  AST_Node_Unary::~AST_Node_Unary() { delete operand; }
  AST_Node_Ternary::~AST_Node_Ternary() { delete exp; delete left; delete right; }
  AST_Node_Parameters::~AST_Node_Parameters() { for (size_t i = 0; i < params.size(); i++) delete params[i]; }
  AST_Node_TempInst::~AST_Node_TempInst() { delete temp; for (size_t i = 0; i < params.size(); i++) delete params[i]; }
  AST_Node_TempKeyInst::~AST_Node_TempKeyInst() { }
  AST_Node_Array::~AST_Node_Array() { for (vector<AST_Node*>::iterator it = elements.begin(); it != elements.end(); ++it) delete *it; }
  AST_Node_Subscript::~AST_Node_Subscript() { delete left; delete index; }
  
  
  //===========================================================================================================================
  //=: ASTOperator Class :=====================================================================================================
  //===========================================================================================================================
  
  void AST_Node            ::operate(ASTOperator *aop, void *param) { aop->operate            (this, param); }
  void AST_Node_Definition ::operate(ASTOperator *aop, void *param) { aop->operate_Definition (this, param); }
  void AST_Node_Scope      ::operate(ASTOperator *aop, void *param) { aop->operate_Scope      (this, param); }
  void AST_Node_Type       ::operate(ASTOperator *aop, void *param) { aop->operate_Type       (this, param); }
  void AST_Node_Unary      ::operate(ASTOperator *aop, void *param) { aop->operate_Unary      (this, param); }
  void AST_Node_sizeof     ::operate(ASTOperator *aop, void *param) { aop->operate_sizeof     (this, param); }
  void AST_Node_Cast       ::operate(ASTOperator *aop, void *param) { aop->operate_Cast       (this, param); }
  void AST_Node_Binary     ::operate(ASTOperator *aop, void *param) { aop->operate_Binary     (this, param); }
  void AST_Node_Ternary    ::operate(ASTOperator *aop, void *param) { aop->operate_Ternary    (this, param); }
  void AST_Node_Parameters ::operate(ASTOperator *aop, void *param) { aop->operate_Parameters (this, param); }
  void AST_Node_Array      ::operate(ASTOperator *aop, void *param) { aop->operate_Array      (this, param); }
  void AST_Node_new        ::operate(ASTOperator *aop, void *param) { aop->operate_new        (this, param); }
  void AST_Node_delete     ::operate(ASTOperator *aop, void *param) { aop->operate_delete     (this, param); }
  void AST_Node_Subscript  ::operate(ASTOperator *aop, void *param) { aop->operate_Subscript  (this, param); }
  void AST_Node_TempInst   ::operate(ASTOperator *aop, void *param) { aop->operate_TempInst   (this, param); }
  void AST_Node_TempKeyInst::operate(ASTOperator *aop, void *param) { aop->operate_TempKeyInst(this, param); }
  
  void AST_Node            ::operate(ConstASTOperator *aop, void *param) const { aop->operate            (this, param); }
  void AST_Node_Definition ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Definition (this, param); }
  void AST_Node_Scope      ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Scope      (this, param); }
  void AST_Node_Type       ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Type       (this, param); }
  void AST_Node_Unary      ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Unary      (this, param); }
  void AST_Node_sizeof     ::operate(ConstASTOperator *aop, void *param) const { aop->operate_sizeof     (this, param); }
  void AST_Node_Cast       ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Cast       (this, param); }
  void AST_Node_Binary     ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Binary     (this, param); }
  void AST_Node_Ternary    ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Ternary    (this, param); }
  void AST_Node_Parameters ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Parameters (this, param); }
  void AST_Node_Array      ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Array      (this, param); }
  void AST_Node_new        ::operate(ConstASTOperator *aop, void *param) const { aop->operate_new        (this, param); }
  void AST_Node_delete     ::operate(ConstASTOperator *aop, void *param) const { aop->operate_delete     (this, param); }
  void AST_Node_Subscript  ::operate(ConstASTOperator *aop, void *param) const { aop->operate_Subscript  (this, param); }
  void AST_Node_TempInst   ::operate(ConstASTOperator *aop, void *param) const { aop->operate_TempInst   (this, param); }
  void AST_Node_TempKeyInst::operate(ConstASTOperator *aop, void *param) const { aop->operate_TempKeyInst(this, param); }
}

namespace jdi
{
  void AST::remap(const remap_set& n) {
    if (root)
      root->remap(n);
  }
  //===========================================================================================================================
  //=: Everything else :=======================================================================================================
  //===========================================================================================================================
  
  void AST::clear() {
    delete root;
    #ifdef DEBUG_MODE
      expression.clear();
    #endif
    root = NULL;
  }
  bool AST::empty() {
    return !root;
  }
  
  void AST::swap(AST& o) {
    AST_Node *r = o.root;
    o.root = root;
    root = r;

    bool greater_is_op = o.tt_greater_is_op;
    o.tt_greater_is_op = tt_greater_is_op;
    tt_greater_is_op = greater_is_op;    
  }
  
  AST::AST():              root(NULL), tt_greater_is_op(true) {}
  AST::AST(AST_Node* r):   root(r),    tt_greater_is_op(true) {}
  AST::AST(definition* d): root(d ? new AST_Node_Definition(d, d->name) : NULL), tt_greater_is_op(true) {}
  AST::AST(value v):       tt_greater_is_op(true) {
    root = new AST_Node(v.toString(), v.type == VT_STRING? AT_STRLITERAL : AT_DECLITERAL);
  }
  
  AST* AST::create_from_instantiation(definition_template* temp, const arg_key &key) {
    return new AST(new AST_Node_TempKeyInst(temp, key));
  }
  AST* AST::create_from_access(definition_scope* scope, string id, string scope_op) {
    if (!scope)
      return NULL;
	  
    return new AST(
      new AST_Node_Scope(
        new AST_Node_Definition(
          scope,
          scope->name
        ),
        new AST_Node(
          id,
          AT_IDENTIFIER
        ),
        scope_op
      )
    );
  }
    
  AST::~AST() {
    delete root;
  }
}
